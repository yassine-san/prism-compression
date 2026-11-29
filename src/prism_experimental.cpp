// PRISM-1: bounded rule-and-correction compressor. C++17, no compression libraries.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>
using B = std::vector<uint8_t>;
constexpr size_t BLOCK = 65536;
void need(bool b) {
    if (!b)
        throw std::runtime_error("invalid or truncated stream");
}
void put(B &v, uint64_t x, int n) {
    for (int i = 0; i < n; i++)
        v.push_back(x >> (8 * i));
}
struct Reader {
    const B &v;
    size_t p = 0;
    uint64_t get(int n) {
        need(n >= 0 && n <= 8 && p + n <= v.size());
        uint64_t x = 0;
        for (int i = 0; i < n; i++)
            x |= uint64_t(v[p++]) << (8 * i);
        return x;
    }
};
uint64_t mask(int w) {
    return w == 8 ? ~uint64_t(0) : ((uint64_t(1) << (8 * w)) - 1);
}
uint64_t word(const B &x, size_t p, int w) {
    uint64_t z = 0;
    for (int j = 0; j < w; j++)
        z |= uint64_t(x[p + j]) << (8 * j);
    return z;
}
int bits(uint64_t x) {
    return x ? 64 - __builtin_clzll(x) : 0;
}
// Canonical LSB-first bit stream; no shifts by 64.
struct BW {
    B &v;
    uint8_t cur = 0;
    int used = 0;
    void write(uint64_t x, int n) {
        while (n) {
            int k = std::min(n, 8 - used);
            cur |= uint8_t(x & ((1u << k) - 1)) << used;
            x >>= k;
            n -= k;
            used += k;
            if (used == 8) {
                v.push_back(cur);
                cur = 0;
                used = 0;
            }
        }
    }
    void end() {
        if (used)
            v.push_back(cur);
        cur = 0;
        used = 0;
    }
};
struct BR {
    Reader &r;
    uint8_t cur = 0;
    int left = 0;
    uint64_t read(int n) {
        uint64_t x = 0;
        int pos = 0;
        while (n) {
            if (!left) {
                cur = r.get(1);
                left = 8;
            }
            int k = std::min(n, left);
            x |= uint64_t(cur & ((1u << k) - 1)) << pos;
            cur >>= k;
            left -= k;
            pos += k;
            n -= k;
        }
        return x;
    }
    void end() {
        if (left)
            need(cur == 0);
        left = 0;
    }
};
uint32_t check(const B &x) {
    uint32_t h = 2166136261u;
    for (auto c : x)
        h = (h ^ c) * 16777619u;
    return h;
}
struct Model {
    int type, w, d, lag;
};
// Numeric candidate: modular finite differences with local fixed-width exact corrections.
B numenc(const B &x, int w, int d) {
    B o;
    o.reserve(x.size() + 1024);
    put(o, w, 1);
    put(o, d, 1);
    size_t nw = x.size() / w;
    uint64_t m = mask(w), prev = 0, prev2 = 0;
    for (size_t base = 0; base < nw; base += 128) {
        size_t n = std::min(size_t(128), nw - base);
        uint64_t z[128], joined = 0;
        for (size_t j = 0; j < n; j++) {
            auto a = word(x, (base + j) * w, w);
            auto pred = d == 0 ? 0 : d == 1 ? prev : 2 * prev - prev2;
            auto r = (a - pred) & m;
            z[j] = ((r << 1) ^ uint64_t(0 - (r >> (w * 8 - 1)))) & m;
            joined |= z[j];
            prev2 = prev;
            prev = a;
        }
        int k = bits(joined);
        o.push_back(k);
        if (k) {
            BW b{o};
            for (size_t j = 0; j < n; j++)
                b.write(z[j], k);
            b.end();
        }
    }
    o.insert(o.end(), x.begin() + nw * w, x.end());
    return o;
}
B numdec(const B &p, size_t n) {
    Reader r{p};
    int w = r.get(1), d = r.get(1);
    need((w == 1 || w == 2 || w == 4 || w == 8) && d <= 2);
    B x;
    x.reserve(n);
    uint64_t m = mask(w), prev = 0, prev2 = 0;
    size_t nw = n / w;
    for (size_t base = 0; base < nw; base += 128) {
        size_t q = std::min(size_t(128), nw - base);
        int k = r.get(1);
        need(k <= 8 * w);
        BR b{r};
        for (size_t j = 0; j < q; j++) {
            uint64_t z = k ? b.read(k) : 0;
            auto delta = (z >> 1) ^ uint64_t(0 - (z & 1));
            auto pred = d == 0 ? 0 : d == 1 ? prev : 2 * prev - prev2;
            auto a = (pred + delta) & m;
            put(x, a, w);
            prev2 = prev;
            prev = a;
        }
        b.end();
    }
    while (x.size() < n)
        x.push_back(r.get(1));
    need(r.p == p.size());
    return x;
}
// Boolean surface candidate: each 256-position bit plane fits parity(mask & index) XOR bias.
B planeenc(const B &x, int lag) {
    B o;
    o.reserve(x.size() + 2048);
    put(o, lag, 2);
    for (size_t base = 0; base < x.size(); base += 256) {
        int n = std::min(size_t(256), x.size() - base);
        uint8_t y[256] = {};
        for (int i = 0; i < n; i++) {
            size_t t = base + i;
            y[i] = x[t] ^ (lag && t >= size_t(lag) ? x[t - lag] : 0);
        }
        for (int bit = 0; bit < 8; bit++) {
            int a[256] = {}, ones = 0;
            for (int i = 0; i < n; i++) {
                int v = (y[i] >> bit) & 1;
                ones += v;
                a[i] = v ? -1 : 1;
            }
            if (!ones || ones == n) {
                o.push_back(ones ? 2 : 1);
                continue;
            }
            int bestmask = 0, best = a[0];
            for (int step = 1; step < 256; step *= 2)
                for (int j = 0; j < 256; j += 2 * step)
                    for (int k = 0; k < step; k++) {
                        int u = a[j + k], v = a[j + k + step];
                        a[j + k] = u + v;
                        a[j + k + step] = u - v;
                    }
            best = a[0];
            for (int j = 1; j < 256; j++)
                if (std::abs(a[j]) > std::abs(best)) {
                    best = a[j];
                    bestmask = j;
                }
            int errs = (n - std::abs(best)) / 2;
            int raw = (n + 7) / 8;
            if (3 + errs < 1 + raw) {
                o.push_back(best < 0 ? 4 : 3);
                o.push_back(bestmask);
                o.push_back(errs);
                for (int i = 0; i < n; i++)
                    if (((y[i] >> bit) & 1) !=
                        (__builtin_parity(unsigned(i & bestmask)) ^ (best < 0)))
                        o.push_back(i);
            } else {
                o.push_back(0);
                for (int j = 0; j < n; j += 8) {
                    uint8_t v = 0;
                    for (int k = 0; k < 8 && j + k < n; k++)
                        v |= ((y[j + k] >> bit) & 1) << k;
                    o.push_back(v);
                }
            }
        }
    }
    return o;
}
B planedec(const B &p, size_t n) {
    Reader r{p};
    int lag = r.get(2);
    need(lag <= 256);
    B x(n);
    for (size_t base = 0; base < n; base += 256) {
        int q = std::min(size_t(256), n - base);
        uint8_t y[256] = {};
        for (int bit = 0; bit < 8; bit++) {
            int type = r.get(1);
            need(type <= 4);
            if (type == 0) {
                for (int j = 0; j < q; j += 8) {
                    auto v = r.get(1);
                    if (q - j < 8)
                        need((v >> (q - j)) == 0);
                    for (int k = 0; k < 8 && j + k < q; k++)
                        y[j + k] |= ((v >> k) & 1) << bit;
                }
            } else if (type == 1 || type == 2) {
                if (type == 2)
                    for (int j = 0; j < q; j++)
                        y[j] |= 1 << bit;
            } else {
                int m = r.get(1), e = r.get(1);
                for (int j = 0; j < q; j++)
                    y[j] |= (__builtin_parity(unsigned(j & m)) ^ (type == 4)) << bit;
                int last = -1;
                for (int j = 0; j < e; j++) {
                    int pos = r.get(1);
                    need(pos < q && pos > last);
                    last = pos;
                    y[pos] ^= 1 << bit;
                }
            }
        }
        for (int j = 0; j < q; j++) {
            size_t t = base + j;
            x[t] = y[j] ^ (lag && t >= size_t(lag) ? x[t - lag] : 0);
        }
    }
    need(r.p == p.size());
    return x;
}
B encode(const B &x, Model m) {
    return m.type == 1 ? numenc(x, m.w, m.d) : planeenc(x, m.lag);
}
std::vector<Model> models(const B &x) {
    std::vector<Model> v;
    for (int w : {1, 2, 4, 8})
        for (int d = 0; d <= 2; d++)
            v.push_back({1, w, d, 0});
    for (int lag : {0, 1, 4, 16, 64, 256})
        v.push_back({2, 0, 0, lag});
    // Exact prefix period is only a model proposal; final bytes still carry corrections.
    for (int lag = 1; lag <= 256 && size_t(lag + 512) <= x.size(); lag++)
        if (!std::memcmp(x.data(), x.data() + lag, 512)) {
            if (lag != 1 && lag != 4 && lag != 16 && lag != 64 && lag != 256)
                v.push_back({2, 0, 0, lag});
            break;
        }
    return v;
}
// Verified whole-block modular polynomial. Seeds are part of the payload.
B polynomial(const B &x) {
    for (int w : {1, 2, 4, 8}) {
        size_t nw = x.size() / w;
        if (nw < 8)
            continue;
        uint64_t m = mask(w);
        auto a = word(x, 0, w), b = word(x, w, w), c = word(x, 2 * w, w);
        uint64_t step = (b - a) & m, acc = (c - 2 * b + a) & m;
        int degree = acc ? 2 : step ? 1 : 0;
        uint64_t cur = a, diff = step;
        bool ok = true;
        for (size_t i = 1; i < nw; i++) {
            cur = (cur + diff) & m;
            diff = (diff + acc) & m;
            if (cur != word(x, i * w, w)) {
                ok = false;
                break;
            }
        }
        if (ok) {
            B o{4, uint8_t(w), uint8_t(degree)};
            for (int i = 0; i <= degree; i++)
                put(o, word(x, i * w, w), w);
            o.insert(o.end(), x.begin() + nw * w, x.end());
            if (o.size() < x.size() + 1)
                return o;
        }
    }
    return {};
}
B polydec(const B &p, size_t n) {
    Reader r{p};
    int w = r.get(1), d = r.get(1);
    need((w == 1 || w == 2 || w == 4 || w == 8) && d <= 2);
    size_t nw = n / w;
    need(nw >= size_t(d + 1));
    uint64_t m = mask(w);
    auto a = r.get(w);
    auto b = d >= 1 ? r.get(w) : a;
    auto c = d >= 2 ? r.get(w) : (2 * b - a) & m;
    uint64_t delta = (b - a) & m, acc = (c - 2 * b + a) & m;
    B x;
    x.reserve(n);
    for (size_t i = 0; i < nw; i++) {
        put(x, a, w);
        a = (a + delta) & m;
        delta = (delta + acc) & m;
    }
    while (x.size() < n)
        x.push_back(r.get(1));
    need(r.p == p.size());
    return x;
}
// Profile: fast evaluates three spaced samples and fully encodes only the winner.
B pack(const B &x, bool full, int family) {
    if (std::all_of(x.begin(), x.end(), [&](uint8_t v) { return v == x[0]; }))
        return B{3, x[0]};
    B poly = polynomial(x);
    if (!poly.empty())
        return poly;
    B best = x;
    int type = 0;
    auto ms = models(x);
    if (full) {
        for (auto m : ms) {
            if (family && m.type != family)
                continue;
            B p = encode(x, m);
            if (p.size() < best.size()) {
                best = std::move(p);
                type = m.type;
            }
        }
    } else {
        B sample;
        size_t s = std::min(size_t(256), x.size());
        for (size_t p : {size_t(0), (x.size() - s) / 2, x.size() - s})
            sample.insert(sample.end(), x.begin() + p, x.begin() + p + s);
        size_t score = sample.size();
        Model win{};
        for (auto m : ms) {
            if (family && m.type != family)
                continue;
            auto p = encode(sample, m);
            if (p.size() < score) {
                score = p.size();
                win = m;
            }
        }
        if (win.type) {
            B p = encode(x, win);
            if (p.size() < best.size()) {
                best = std::move(p);
                type = win.type;
            }
        }
    }
    best.insert(best.begin(), type);
    return best;
}
void write(std::ofstream &f, const B &x) {
    f.write((const char *)x.data(), x.size());
    if (!f)
        throw std::runtime_error("output write failed");
}
B read(std::ifstream &f, size_t n) {
    B x(n);
    f.read((char *)x.data(), n);
    need(size_t(f.gcount()) == n);
    return x;
}
int main(int argc, char **argv) {
    try {
        if (argc < 4) {
            std::cerr << "Usage: prism c|d input output [fast|full|numeric|surface]\n";
            return 2;
        }
        need(std::string(argv[2]) != argv[3]);
        if (std::filesystem::exists(argv[3]))
            need(!std::filesystem::equivalent(argv[2], argv[3]));
        std::ifstream in(argv[2], std::ios::binary);
        if (!in)
            throw std::runtime_error("cannot open input");
        std::ofstream out(argv[3], std::ios::binary);
        if (!out)
            throw std::runtime_error("cannot open output");
        std::string op = argv[1];
        if (op == "c") {
            write(out, B{'P', 'R', 'S', 'M', 1, 0, 0, 0});
            std::string profile = argc > 4 ? argv[4] : "fast";
            need(profile == "fast" || profile == "full" || profile == "numeric" ||
                 profile == "surface");
            B x(BLOCK);
            while (in) {
                in.read((char *)x.data(), BLOCK);
                size_t n = in.gcount();
                if (!n)
                    break;
                x.resize(n);
                B p = pack(x, profile != "fast",
                           profile == "numeric"   ? 1
                           : profile == "surface" ? 2
                                                  : 0);
                B h;
                put(h, n, 4);
                put(h, p.size(), 4);
                put(h, check(x), 4);
                write(out, h);
                write(out, p);
                x.resize(BLOCK);
            }
            if (in.bad())
                throw std::runtime_error("input read failed");
            write(out, B(12, 0));
        } else if (op == "d") {
            need(read(in, 8) == B({'P', 'R', 'S', 'M', 1, 0, 0, 0}));
            while (true) {
                B h = read(in, 12);
                Reader r{h};
                size_t n = r.get(4), sz = r.get(4);
                uint32_t hash = r.get(4);
                if (!n) {
                    need(!sz && !hash);
                    need(in.peek() == EOF);
                    break;
                }
                need(n <= BLOCK && sz >= 1 && sz <= n + 1);
                B p = read(in, sz), x;
                int type = p[0];
                p.erase(p.begin());
                if (type == 0) {
                    need(p.size() == n);
                    x = std::move(p);
                } else if (type == 1)
                    x = numdec(p, n);
                else if (type == 2)
                    x = planedec(p, n);
                else if (type == 3) {
                    need(p.size() == 1);
                    x.assign(n, p[0]);
                } else if (type == 4)
                    x = polydec(p, n);
                else
                    need(false);
                need(check(x) == hash);
                write(out, x);
            }
        } else
            throw std::runtime_error("operation must be c or d");
        out.flush();
        if (!out)
            throw std::runtime_error("output flush failed");
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "prism: " << e.what() << "\n";
        return 1;
    }
}
