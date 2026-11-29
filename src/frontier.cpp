// New experiments in non-linear coordinates, global constraints and symmetry orbits.
#define ALTERNATIVES_NO_MAIN
#include "alternatives.cpp"
uint64_t ror(uint64_t x, int k) {
    return k ? (x >> k) | (x << (64 - k)) : x;
}
B orbitenc(const B &x, bool symmetry = true) {
    size_t n = x.size() / 8;
    if (!n)
        return x;
    std::vector<uint64_t> reps(n), dict;
    B orientations(n);
    for (size_t i = 0; i < n; i++) {
        uint64_t v = word(x, 8 * i, 8), best = ~uint64_t(0);
        int tag = 0;
        for (int k = 0; k < (symmetry ? 64 : 1); k++) {
            uint64_t y = ror(v, k);
            if (y < best) {
                best = y;
                tag = k;
            }
            if (symmetry && ~y < best) {
                best = ~y;
                tag = k | 64;
            }
        }
        reps[i] = best;
        orientations[i] = tag;
    }
    dict = reps;
    std::sort(dict.begin(), dict.end());
    dict.erase(std::unique(dict.begin(), dict.end()), dict.end());
    B o;
    put(o, dict.size(), 2);
    for (auto v : dict)
        put(o, v, 8);
    int k = bits(dict.size() - 1);
    BW b{o};
    for (size_t i = 0; i < n; i++) {
        auto j = std::lower_bound(dict.begin(), dict.end(), reps[i]) - dict.begin();
        b.write(j, k);
        if (symmetry)
            b.write(orientations[i], 7);
    }
    b.end();
    o.insert(o.end(), x.begin() + n * 8, x.end());
    return o;
}
B orbitdec(const B &p, size_t n, bool symmetry = true) {
    Reader r{p};
    size_t q = n / 8, d = r.get(2);
    need(q > 0 && d > 0 && d <= q);
    std::vector<uint64_t> dict(d);
    for (size_t i = 0; i < d; i++) {
        dict[i] = r.get(8);
        if (i)
            need(dict[i] > dict[i - 1]);
    }
    int k = bits(d - 1);
    B x;
    BR b{r};
    for (size_t i = 0; i < q; i++) {
        size_t j = b.read(k);
        int t = symmetry ? b.read(7) : 0;
        need(j < d);
        uint64_t v = ror(dict[j], (64 - (t & 63)) & 63);
        if (t & 64)
            v = ~v;
        put(x, v, 8);
    }
    b.end();
    while (x.size() < n)
        x.push_back(r.get(1));
    need(r.p == p.size());
    return x;
}
B oddtransform(const B &x, uint16_t a) {
    B y = x;
    for (size_t i = 0; i + 1 < x.size(); i += 2) {
        uint16_t v = uint16_t(word(x, i, 2) * a);
        y[i] = v;
        y[i + 1] = v >> 8;
    }
    return y;
}
B oddenc(const B &x) {
    B best;
    for (int a : {3, 5, 17, 257, 65521}) {
        B y = subsetenc(oddtransform(x, a));
        B p;
        put(p, a, 2);
        p.insert(p.end(), y.begin(), y.end());
        if (best.empty() || p.size() < best.size())
            best = std::move(p);
    }
    return best;
}
B odddec(const B &p, size_t n) {
    Reader r{p};
    uint16_t a = r.get(2);
    need(a & 1);
    uint16_t inv = 1;
    for (int i = 0; i < 4; i++)
        inv = uint16_t(uint32_t(inv) * (2u - uint32_t(a) * inv));
    B body(p.begin() + 2, p.end());
    return oddtransform(subsetdec(body, n), inv);
}
B constraint(const B &x, int k, bool inverse, bool use_sum = true) {
    size_t q = x.size() / k;
    B y = x;
    if (!inverse) {
        for (size_t row = 0; row < q; row++) {
            uint8_t sum = 0;
            for (int col = 0; col < k; col++) {
                sum += x[row * k + col];
                if (col < k - 1)
                    y[col * q + row] = x[row * k + col];
            }
            y[(k - 1) * q + row] = use_sum ? sum : x[row * k + k - 1];
        }
    } else {
        for (size_t row = 0; row < q; row++) {
            uint8_t sum = x[(k - 1) * q + row];
            for (int col = 0; col < k - 1; col++) {
                y[row * k + col] = x[col * q + row];
                if (use_sum)
                    sum -= x[col * q + row];
            }
            y[row * k + k - 1] = sum;
        }
    }
    return y;
}
B constraintenc(const B &x, bool use_sum = true) {
    B best;
    for (int k : {4, 16, 64}) {
        B z = subsetenc(constraint(x, k, false, use_sum));
        z.insert(z.begin(), k);
        if (best.empty() || z.size() < best.size())
            best = std::move(z);
    }
    return best;
}
B constraintdec(const B &p, size_t n, bool use_sum = true) {
    need(!p.empty());
    int k = p[0];
    need(k == 4 || k == 16 || k == 64);
    B body(p.begin() + 1, p.end());
    return constraint(subsetdec(body, n), k, true, use_sum);
}
int main(int argc, char **argv) {
    try {
        if (argc < 4)
            return 2;
        init();
        need(std::string(argv[2]) != argv[3]);
        if (std::filesystem::exists(argv[3]))
            need(!std::filesystem::equivalent(argv[2], argv[3]));
        std::ifstream in(argv[2], std::ios::binary);
        need(bool(in));
        std::ofstream out(argv[3], std::ios::binary);
        need(bool(out));
        std::string op = argv[1];
        if (op == "c") {
            need(argc == 5);
            std::string mode = argv[4];
            int id = mode == "orbit"        ? 1
                     : mode == "odd"        ? 2
                     : mode == "constraint" ? 3
                     : mode == "direct"     ? 4
                     : mode == "transpose"  ? 5
                                            : 0;
            need(id);
            write(out, B{'F', 'R', 'N', 'T', 1, 0, 0, 0});
            B x(BLOCK);
            while (in) {
                in.read((char *)x.data(), BLOCK);
                size_t n = in.gcount();
                if (!n)
                    break;
                x.resize(n);
                B p = id == 1   ? orbitenc(x)
                      : id == 2 ? oddenc(x)
                      : id == 3 ? constraintenc(x)
                      : id == 4 ? orbitenc(x, false)
                                : constraintenc(x, false);
                int type = id;
                if (p.size() >= n) {
                    p = x;
                    type = 0;
                }
                p.insert(p.begin(), type);
                B h;
                put(h, n, 4);
                put(h, p.size(), 4);
                put(h, check(x), 4);
                write(out, h);
                write(out, p);
                x.resize(BLOCK);
            }
            need(!in.bad());
            write(out, B(12));
        } else if (op == "d") {
            need(read(in, 8) == B({'F', 'R', 'N', 'T', 1, 0, 0, 0}));
            while (true) {
                B h = read(in, 12);
                Reader r{h};
                size_t n = r.get(4), sz = r.get(4);
                uint32_t hash = r.get(4);
                if (!n) {
                    need(!sz && !hash && in.peek() == EOF);
                    break;
                }
                need(n <= BLOCK && sz >= 1 && sz <= n + 1);
                B p = read(in, sz), x;
                int id = p[0];
                p.erase(p.begin());
                if (id == 0) {
                    need(p.size() == n);
                    x = p;
                } else if (id == 1)
                    x = orbitdec(p, n);
                else if (id == 2)
                    x = odddec(p, n);
                else if (id == 3)
                    x = constraintdec(p, n);
                else if (id == 4)
                    x = orbitdec(p, n, false);
                else if (id == 5)
                    x = constraintdec(p, n, false);
                else
                    need(false);
                need(check(x) == hash);
                write(out, x);
            }
        } else
            need(false);
        out.flush();
        need(bool(out));
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "frontier: " << e.what() << "\n";
        return 1;
    }
}
