// Independent representation experiments; shared byte I/O and framing only.
#define main prism_unused_main
#include "prism_experimental.cpp"
#undef main
// Fixed 512-bit unsigned integer, implemented here; no arbitrary-precision dependency.
struct U {
    std::array<uint32_t, 16> a{};
    U(uint64_t v = 0) {
        a[0] = v;
        a[1] = v >> 32;
    }
    bool operator<(const U &b) const {
        for (int i = 15; i >= 0; i--)
            if (a[i] != b.a[i])
                return a[i] < b.a[i];
        return false;
    }
    bool operator==(const U &b) const {
        return a == b.a;
    }
    U operator+(const U &b) const {
        U o;
        uint64_t c = 0;
        for (int i = 0; i < 16; i++) {
            c += uint64_t(a[i]) + b.a[i];
            o.a[i] = c;
            c >>= 32;
        }
        need(!c);
        return o;
    }
    U operator-(const U &b) const {
        need(!(*this < b));
        U o;
        uint64_t borrow = 0;
        for (int i = 0; i < 16; i++) {
            uint64_t v = uint64_t(b.a[i]) + borrow;
            o.a[i] = uint32_t(uint64_t(a[i]) - v);
            borrow = uint64_t(a[i]) < v;
        }
        return o;
    }
    U operator*(uint32_t v) const {
        U o;
        uint64_t c = 0;
        for (int i = 0; i < 16; i++) {
            c += uint64_t(a[i]) * v;
            o.a[i] = c;
            c >>= 32;
        }
        need(!c);
        return o;
    }
    U operator/(uint32_t v) const {
        need(v);
        U o;
        uint64_t rem = 0;
        for (int i = 15; i >= 0; i--) {
            uint64_t z = (rem << 32) | a[i];
            o.a[i] = z / v;
            rem = z % v;
        }
        return o;
    }
    U &operator+=(const U &b) {
        return *this = *this + b;
    }
    U &operator-=(const U &b) {
        return *this = *this - b;
    }
    U operator<<(int n) const {
        U o;
        for (int i = 0; i < 16; i++)
            if (i + n / 32 < 16) {
                o.a[i + n / 32] |= a[i] << (n % 32);
                if (n % 32 && i + n / 32 + 1 < 16)
                    o.a[i + n / 32 + 1] |= a[i] >> (32 - n % 32);
            }
        return o;
    }
    U &operator|=(const U &b) {
        for (int i = 0; i < 16; i++)
            a[i] |= b.a[i];
        return *this;
    }
    void shr8() {
        for (int i = 0; i < 16; i++)
            a[i] = (a[i] >> 8) | (i < 15 ? a[i + 1] << 24 : 0);
    }
};
U permutations(const int *cnt) {
    U total = 1;
    int used = 0;
    for (int c = 0; c < 256; c++) {
        for (int j = 1; j <= cnt[c]; j++)
            total = total * uint32_t(used + j) / uint32_t(j);
        used += cnt[c];
    }
    return total;
}
uint64_t choose64[65][65];
void init() {
    for (int n = 0; n <= 64; n++) {
        choose64[n][0] = choose64[n][n] = 1;
        for (int k = 1; k < n; k++)
            choose64[n][k] = choose64[n - 1][k - 1] + choose64[n - 1][k];
    }
}
// A: encode each bitplane as a subset's cardinality and exact combinatorial rank.
B subsetenc(const B &x) {
    B o;
    BW b{o};
    for (size_t base = 0; base < x.size(); base += 64) {
        int n = std::min(size_t(64), x.size() - base);
        for (int bit = 0; bit < 8; bit++) {
            int k = 0;
            uint64_t rank = 0;
            for (int i = 0; i < n; i++)
                if ((x[base + i] >> bit) & 1) {
                    ++k;
                    rank += choose64[i][k];
                }
            b.write(k, 7);
            b.write(rank, bits(choose64[n][k] - 1));
        }
    }
    b.end();
    return o;
}
B subsetdec(const B &p, size_t n) {
    Reader r{p};
    BR b{r};
    B x(n);
    for (size_t base = 0; base < n; base += 64) {
        int q = std::min(size_t(64), n - base);
        for (int bit = 0; bit < 8; bit++) {
            int k = b.read(7);
            need(k <= q);
            uint64_t total = choose64[q][k], rank = b.read(bits(total - 1));
            need(rank < total);
            int pos = q - 1;
            for (int j = k; j >= 1; j--) {
                while (pos >= j && choose64[pos][j] > rank)
                    --pos;
                need(pos >= j - 1);
                x[base + pos] |= 1 << bit;
                rank -= choose64[pos][j];
                --pos;
            }
            need(rank == 0);
        }
    }
    b.end();
    need(r.p == p.size());
    return x;
}
// B: represent vectors by a basis and coordinates in their exact GF(2) span.
B spanenc(const B &x, int w) {
    B o{uint8_t(w)};
    size_t nv = x.size() / w;
    for (size_t base = 0; base < nv; base += 256) {
        size_t n = std::min(size_t(256), nv - base);
        uint64_t basis[64] = {};
        int idx[64] = {}, rank = 0;
        B raw;
        for (size_t j = 0; j < n; j++) {
            auto v = word(x, (base + j) * w, w);
            for (int bit = w * 8 - 1; bit >= 0; bit--)
                if ((v >> bit) & 1) {
                    if (basis[bit])
                        v ^= basis[bit];
                    else {
                        basis[bit] = v;
                        idx[bit] = rank++;
                        put(raw, v, w);
                        break;
                    }
                }
        }
        o.push_back(rank);
        o.insert(o.end(), raw.begin(), raw.end());
        BW out{o};
        for (size_t j = 0; j < n; j++) {
            auto v = word(x, (base + j) * w, w);
            uint64_t coord = 0;
            for (int bit = w * 8 - 1; bit >= 0; bit--)
                if ((v >> bit) & 1) {
                    v ^= basis[bit];
                    coord |= uint64_t(1) << idx[bit];
                }
            out.write(coord, rank);
        }
        out.end();
    }
    o.insert(o.end(), x.begin() + nv * w, x.end());
    return o;
}
B spandec(const B &p, size_t n) {
    Reader r{p};
    int w = r.get(1);
    need(w == 1 || w == 8);
    B x;
    x.reserve(n);
    size_t nv = n / w;
    for (size_t base = 0; base < nv; base += 256) {
        size_t q = std::min(size_t(256), nv - base);
        int rank = r.get(1);
        need(rank <= 8 * w && rank <= int(q));
        uint64_t basis[64];
        for (int j = 0; j < rank; j++)
            basis[j] = r.get(w);
        BR b{r};
        for (size_t i = 0; i < q; i++) {
            auto c = b.read(rank);
            uint64_t v = 0;
            while (c) {
                int j = __builtin_ctzll(c);
                v ^= basis[j];
                c &= c - 1;
            }
            put(x, v, w);
        }
        b.end();
    }
    while (x.size() < n)
        x.push_back(r.get(1));
    need(r.p == p.size());
    return x;
}
// C: factor a Boolean truth table by recursively sharing identical/complementary halves.
// No fitted predictor, error stream, dictionary or external state.
struct Node {
    int tag = 5, cost = 0;
};
void treeplan(const B &t, size_t a, size_t n, size_t id, std::vector<Node> &nodes) {
    Node cur{5, int(3 + n)};
    bool z = true, o = true;
    for (size_t i = a; i < a + n; i++) {
        z &= t[i] == 0;
        o &= t[i] == 1;
    }
    if (z || o) {
        nodes[id] = {o ? 1 : 0, 3};
        return;
    }
    if (n > 1) {
        size_t h = n / 2;
        bool eq = true, comp = true;
        for (size_t i = 0; i < h; i++) {
            eq &= t[a + i] == t[a + h + i];
            comp &= t[a + i] != t[a + h + i];
        }
        treeplan(t, a, h, id * 2, nodes);
        if (eq || comp) {
            int c = 3 + nodes[id * 2].cost;
            if (c < cur.cost)
                cur = {eq ? 2 : 3, c};
        } else {
            treeplan(t, a + h, h, id * 2 + 1, nodes);
            int c = 3 + nodes[id * 2].cost + nodes[id * 2 + 1].cost;
            if (c < cur.cost)
                cur = {4, c};
        }
    }
    nodes[id] = cur;
}
void treewrite(const B &t, size_t a, size_t n, size_t id, const std::vector<Node> &nodes, BW &b) {
    int tag = nodes[id].tag;
    b.write(tag, 3);
    if (tag <= 1)
        return;
    if (tag == 5) {
        for (size_t i = a; i < a + n; i++)
            b.write(t[i], 1);
        return;
    }
    treewrite(t, a, n / 2, id * 2, nodes, b);
    if (tag == 4)
        treewrite(t, a + n / 2, n / 2, id * 2 + 1, nodes, b);
}
void treeread(B &t, size_t a, size_t n, BR &b) {
    int tag = b.read(3);
    need(tag <= 5);
    if (tag <= 1) {
        std::fill(t.begin() + a, t.begin() + a + n, tag);
        return;
    }
    if (tag == 5) {
        for (size_t i = a; i < a + n; i++)
            t[i] = b.read(1);
        return;
    }
    need(n > 1);
    size_t h = n / 2;
    treeread(t, a, h, b);
    if (tag == 4)
        treeread(t, a + h, h, b);
    else
        for (size_t i = 0; i < h; i++)
            t[a + h + i] = t[a + i] ^ (tag == 3);
}
B treeenc(const B &x) {
    B o;
    BW b{o};
    for (size_t base = 0; base < x.size(); base += 256) {
        size_t q = std::min(size_t(256), x.size() - base);
        B t(2048);
        for (int bit = 0; bit < 8; bit++)
            for (size_t i = 0; i < q; i++)
                t[bit * 256 + i] = (x[base + i] >> bit) & 1;
        std::vector<Node> nodes(4096);
        treeplan(t, 0, 2048, 1, nodes);
        treewrite(t, 0, 2048, 1, nodes, b);
    }
    b.end();
    return o;
}
B treedec(const B &p, size_t n) {
    Reader r{p};
    BR b{r};
    B x(n);
    for (size_t base = 0; base < n; base += 256) {
        size_t q = std::min(size_t(256), n - base);
        B t(2048);
        treeread(t, 0, 2048, b);
        for (int bit = 0; bit < 8; bit++) {
            for (size_t i = 0; i < q; i++)
                x[base + i] |= t[bit * 256 + i] << bit;
            for (size_t i = q; i < 256; i++)
                need(t[bit * 256 + i] == 0);
        }
    }
    b.end();
    need(r.p == p.size());
    return x;
}
// D: sorted multiset + exact original-order rank, counting all ordering information.
int ubits(U x) {
    for (int i = 15; i >= 0; i--)
        if (x.a[i])
            return i * 32 + bits(x.a[i]);
    return 0;
}
B sortenc(const B &x) {
    B o;
    for (size_t base = 0; base < x.size(); base += 64) {
        int n = std::min(size_t(64), x.size() - base), cnt[256] = {}, distinct = 0;
        for (int i = 0; i < n; i++)
            cnt[x[base + i]]++;
        U total = permutations(cnt);
        for (int c : cnt)
            if (c)
                distinct++;
        o.push_back(distinct);
        for (int i = 0; i < 256; i++)
            if (cnt[i]) {
                o.push_back(i);
                o.push_back(cnt[i]);
            }
        int bytes = (ubits(total - 1) + 7) / 8;
        U rank = 0;
        for (int i = 0; i < n; i++) {
            int value = x[base + i], below = 0;
            for (int j = 0; j < value; j++)
                below += cnt[j];
            rank += total * below / (n - i);
            total = total * cnt[value] / (n - i);
            cnt[value]--;
        }
        for (int i = 0; i < bytes; i++) {
            o.push_back(uint8_t(rank.a[0]));
            rank.shr8();
        }
    }
    return o;
}
B sortdec(const B &p, size_t n) {
    Reader r{p};
    B x;
    x.reserve(n);
    while (x.size() < n) {
        int q = std::min(size_t(64), n - x.size()), distinct = r.get(1), cnt[256] = {}, sum = 0,
            last = -1;
        need(distinct >= 1 && distinct <= q);
        U total;
        for (int j = 0; j < distinct; j++) {
            int c = r.get(1), count = r.get(1);
            need(c > last && count >= 1 && count <= q);
            last = c;
            cnt[c] = count;
            sum += count;
        }
        need(sum == q);
        total = permutations(cnt);
        int bytes = (ubits(total - 1) + 7) / 8;
        U rank = 0;
        for (int j = 0; j < bytes; j++)
            rank |= U(r.get(1)) << (8 * j);
        need(rank < total);
        for (int i = 0; i < q; i++) {
            int value = 0;
            for (; value < 256; value++) {
                if (!cnt[value])
                    continue;
                U branch = total * cnt[value] / (q - i);
                if (rank < branch) {
                    total = branch;
                    cnt[value]--;
                    x.push_back(value);
                    break;
                }
                rank -= branch;
            }
            need(value < 256);
        }
    }
    need(r.p == p.size());
    return x;
}
#ifndef ALTERNATIVES_NO_MAIN
int main(int argc, char **argv) {
    try {
        if (argc < 4) {
            std::cerr << "Usage: alternatives c|d input output subset|span|tree|sort\n";
            return 2;
        }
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
            int id = mode == "subset" ? 1
                     : mode == "span" ? 2
                     : mode == "tree" ? 3
                     : mode == "sort" ? 4
                                      : 0;
            need(id);
            write(out, B{'A', 'L', 'T', 'S', 1, 0, 0, 0});
            B x(BLOCK);
            while (in) {
                in.read((char *)x.data(), BLOCK);
                size_t n = in.gcount();
                if (!n)
                    break;
                x.resize(n);
                B p;
                if (id == 1)
                    p = subsetenc(x);
                else if (id == 2) {
                    p = spanenc(x, 1);
                    B q = spanenc(x, 8);
                    if (q.size() < p.size())
                        p = std::move(q);
                } else if (id == 3)
                    p = treeenc(x);
                else
                    p = sortenc(x);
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
            need(read(in, 8) == B({'A', 'L', 'T', 'S', 1, 0, 0, 0}));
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
                    x = subsetdec(p, n);
                else if (id == 2)
                    x = spandec(p, n);
                else if (id == 3)
                    x = treedec(p, n);
                else if (id == 4)
                    x = sortdec(p, n);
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
        std::cerr << "alternatives: " << e.what() << "\n";
        return 1;
    }
}

#endif
