#include "patch.hpp"
#include <QtEndian>
#include <array>
#include <stdexcept>

namespace patch {
quint32 crc(QByteArrayView data) {
    static constexpr auto table = [] {
        std::array<quint32,256> values{};
        for (unsigned i = 0; i < 256; ++i) {
            quint32 v = i;
            for (int j = 0; j < 8; ++j) v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0);
            values[i] = v;
        }
        return values;
    }();
    quint32 result = ~0u;
    for (unsigned char c : data) result = table[(result ^ c) & 255] ^ (result >> 8);
    return ~result;
}

namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid, truncated or oversized patch.");
}

struct Reader {
    QByteArrayView bytes;
    int pos = 0;
    int byte() {
        require(pos < bytes.size());
        return static_cast<unsigned char>(bytes[pos++]);
    }
    int big(int count) {
        int n = 0;
        while (count--) n = n*256 + byte();
        return n;
    }
    int number() {
        qint64 value = 0;
        for (qint64 step = 1; step <= (1LL << 28); step *= 128) {
            int b = byte();
            value += (b & 127)*step;
            require(value <= 0x7fffffff);
            if (b & 128) return int(value);
            value += step*128;
        }
        throw std::runtime_error("Invalid patch number.");
    }
    QByteArrayView take(int n) {
        require(n <= bytes.size()-pos);
        pos += n;
        return bytes.sliced(pos-n,n);
    }
};

QByteArray ips(QByteArray out, Reader r) {
    for (;;) {
        int offset = r.big(3);
        if (offset == 0x454f46) break;
        int length = r.big(2);
        bool run = !length;
        if (run) length = r.big(2);
        require(length && offset+length <= limit);
        if (out.size() < offset+length) out.resize(offset+length, 0);
        if (run) memset(out.data()+offset, r.byte(), length);
        else memcpy(out.data()+offset, r.take(length).data(), length);
    }
    if (r.pos != r.bytes.size()) out.resize(r.big(3), 0);
    require(r.pos == r.bytes.size());
    return out;
}

QByteArray bps(const QByteArray& source, int size, Reader r) {
    r.take(r.number());
    QByteArray out;
    out.reserve(size);
    int cursor[2]{};
    while (r.pos < r.bytes.size()) {
        int command = r.number(), mode = command & 3, length = (command >> 2)+1;
        require(length <= size-out.size());
        if (mode == 0) {
            require(out.size()+length <= source.size());
            out.append(source.constData()+out.size(), length);
        } else if (mode == 1) {
            out.append(r.take(length));
        } else {
            int delta = r.number();
            int& at = cursor[mode-2];
            at += (delta & 1) ? -(delta >> 1) : delta >> 1;
            require(at >= 0);
            if (mode == 2) {
                require(qint64(at)+length <= source.size());
                out.append(source.constData()+at, length);
                at += length;
            } else {
                require(at < out.size());
                // Target copies may overlap the bytes being appended.
                while (length--) out.append(out.at(at++));
            }
        }
    }
    require(out.size() == size);
    return out;
}
}

QByteArray apply(const QByteArray& source, const QByteArray& file, bool ds) {
    const int maxRom = ds ? dsLimit : limit;
    require(source.size() <= maxRom && file.size() <= (ds ? dsLimit : 2*limit));
    QByteArrayView bytes(file);
    if (file.startsWith("PATCH")) return ips(source,{bytes,5});
    bool ups = file.startsWith("UPS1");
    require((ups || file.startsWith("BPS1")) && file.size() >= 18);
    auto checksum = [&](int offset) {
        return qFromLittleEndian<quint32>(file.constData()+file.size()-offset);
    };
    if (checksum(4) != crc(bytes.first(file.size()-4)))
        throw std::runtime_error("Patch checksum failed.");
    Reader r{bytes.first(file.size()-12),4};
    int input = r.number(), size = r.number();
    require(input <= maxRom && size <= maxRom);
    auto from = checksum(12), to = checksum(8), actual = crc(source);
    if (ups && (actual != from || input != source.size())) {
        std::swap(input,size);
        std::swap(from,to);
    }
    if (input != source.size() || actual != from)
        throw std::runtime_error("This patch needs a different base ROM.");
    QByteArray out;
    if (ups) {
        out = source;
        out.resize(std::max(input,size), 0);
        qsizetype at = 0;
        while (r.pos < r.bytes.size()) {
            at += r.number();
            require(at < out.size());
            while (int mask = r.byte()) {
                require(at < out.size());
                out[at++] ^= char(mask);
            }
            ++at;
        }
        out.truncate(size);
    } else out = bps(source,size,r);
    if (crc(out) != to) throw std::runtime_error("Patched ROM checksum failed.");
    return out;
}
}
