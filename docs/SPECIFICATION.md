# Experimental compression formats, version 1

All formats accept any finite byte string, including empty files. Bit order inside an encoded bitstream is least-significant bit first. All multi-byte integers and source numeric words are little-endian. No filename, extension, external model or shared dictionary participates in reconstruction. Padding bits must be zero. Output is streaming in blocks of at most 65,536 bytes. Implementation is the normative reference for ties between equal-sized candidates.

## Container shared by every experiment

8-byte header: ASCII `PRSM` for Prism, `ALTS` for alternatives, followed by bytes `01 00 00 00`. Each block has uint32 uncompressed length N, uint32 payload length P, uint32 checksum, then P bytes. The checksum is FNV-1a over uncompressed bytes: start 2166136261, for each byte b replace h with ((h XOR b)*16777619) modulo 2^32. It is an accidental-corruption check, not cryptographic authentication. A 12-byte all-zero record ends the stream; trailing bytes are rejected. Empty input occupies 20 bytes.

Every payload starts with one mode byte. Mode 0 means exactly N raw bytes follow. The encoder uses raw mode whenever its candidate body is not smaller than N. Therefore output length is at most N_total + 13*ceil(N_total/65536) + 20, even on incompressible inputs. Decoder rejects N>65536, P>N+1, missing bytes, unsupported modes and checksum failures. Filesystem output is not transactional: decoding an invalid stream can leave a partial output. Existing output paths are overwritten; keep backups. Experimental version rejects paths referring to the input file, including hardlinks. Do not use the earlier baseline for untrusted operational use.

## Prism: Position/Rule Information Surface Model

The initial and frozen experimental implementations are separate. `src/prism_baseline.cpp` is the first prototype; `src/prism_experimental.cpp` is the later frozen experimental baseline used in the final comparison. Neither is a claim of historical novelty.

Mode 1, modular numerical representation: body begins uint8 word width W in {1,2,4,8}, uint8 degree D in {0,1,2}. Interpret floor(N/W) source words. State starts prev=prev2=0 and continues across groups. Prediction is 0, prev, or 2*prev-prev2 according to D, computed modulo 2^(8W). Let unsigned modular residual r=(a-prediction) mod 2^(8W). Store z=((r<<1) XOR -(r>>(8W-1))) mod 2^(8W). Groups contain up to 128 words; each group starts with uint8 K, the maximum bit length of its z values, then all z values packed in exactly K bits each, then zero padding to byte boundary. K=0 has no packed data. Inverse residual is (z>>1) XOR -(z&1), interpreted modulo word width; add prediction and advance state. Append any N mod W trailing source bytes verbatim.

Mode 2, Boolean surface representation: body begins uint16 lag L (0 disables lag; experimental decoder accepts 0..256). Form y[i]=x[i] XOR x[i-L] when L>0 and i>=L; otherwise y[i]=x[i]. Split into tiles of at most 256 bytes and, within each tile, process source bit positions 0..7. For each plane store a uint8 tag:

* 0: literal bitplane, ceil(tile_length/8) bytes, index i in bit i mod 8.
* 1: all zero.
* 2: all one.
* 3 or 4: uint8 mask M, uint8 exception count E, then E strictly increasing uint8 positions. Predicted plane bit at i is parity(i AND M) XOR (tag==4); flip exactly the listed positions.

Choose the mask and bias with fewest exceptions, using a signed Boolean correlation transform over 256 positions. Zero-fill correlation inputs outside the short tile (not fake observed bits). Store affine form only when `3+E < 1+ceil(tile_length/8)`; constant planes have their own tags. Decoder reconstructs y then x sequentially using stored lag.

Mode 3: one uint8 value, repeated N times. Baseline and experimental both recognize constant blocks.

Mode 4, experimental only: uint8 width W, uint8 degree D in {0,1,2}, followed by D+1 seed words of W bytes each, then N mod W raw tail bytes. With seeds a,b,c, missing b defaults to a and missing c to 2b-a. Let delta=b-a and acceleration=c-2b+a. Output a and repeatedly update a+=delta; delta+=acceleration modulo word width. Encoder verifies the entire block against this generator before using it. No correction data exists in this mode.

`full` enumerates 12 numeric configurations and six surface lags {0,1,4,16,64,256}; experimental adds the first lag<=256 whose next 512 bytes equal the first 512, if distinct. This is just a candidate; full actual encoding and raw fallback preserve exactness for later changes. Experimental mode 4 is tried first after constants. `numeric` and `surface` restrict the expensive model search but retain the constant/polynomial shortcuts in experimental code.

`fast` scores candidates on three concatenated samples: prefix, centered window, suffix. Initial prototype uses 1024 bytes per window; frozen experimental uses 256. It then fully encodes the sample winner and retains it only when smaller than raw. This heuristic can miss a better candidate. In particular, it substantially worsened near-quadratic compression; preserved results make that regression visible. No global optimality is claimed.

## Alternative A: SUBSET — combinatorial subset ranks

ALTS mode 1. Divide source into tiles of up to 64 bytes. For each of eight bitplanes, the one positions form a subset S of {0,...,q-1}. Write cardinality K in 7 bits. If positions in ascending order are s_1,...,s_K, define rank R=sum(j=1..K) C(s_j,j). This bijects the K-subsets to integers 0..C(q,K)-1. Write R in bit_length(C(q,K)-1) bits. Zero and full subsets require no rank bits. Concatenate all tiles/planes without byte padding between them; pad only at the end of the block.

Decoder reads K and R, then for j=K down to 1 chooses the largest position s with C(s,j)<=R, subtracts C(s,j), and continues strictly below s. Out-of-range K and R are invalid. This stores cardinality plus the exact location index; it is not a predictor with residuals. The Pascal table has 65*65 uint64 entries; C(64,32)<2^64.

## Alternative B: SPAN — binary subspace coordinates

ALTS mode 2. Body begins uint8 W, either 1 or 8. Interpret full source words as vectors over GF(2). Groups contain up to 256 vectors. Construct a basis by scanning source words and eliminating their highest set bit against previously inserted basis vectors. An unmatched pivot inserts the reduced vector. Basis slots are in insertion order; no row reordering is needed in the stream.

Per group store uint8 rank R, then R basis vectors of W bytes, then exactly R bits of coordinates per source vector, zero-padded to a byte boundary at the end of the group. Coordinate bit j selects basis vector j for XOR. Append trailing N mod W source bytes raw. Encoder tests both widths and selects the smaller complete body. Decoder reads basis and XORs selected vectors; it need not reproduce elimination. Rank cannot exceed 8W or group length. No exceptions or residual channel exists: every vector is wholly represented in the stored subspace.

## Alternative C: FOLD — recursive Boolean-table factorization

ALTS mode 3. Each tile of up to 256 source bytes becomes a 2048-bit truth table: t[256*b+i] is source bit b at byte i, for b=0..7. Unused positions in the last tile are zero. Encode the table as a recursive equal-halves tree. Every node starts with a 3-bit tag:

* 0: fill this entire node's range with zero.
* 1: fill with one.
* 2: decode first half once; duplicate it into the second half.
* 3: decode first half once; complement it into the second half.
* 4: decode first half, then independently decode second half.
* 5: literal node-length bits.
* 6 and 7: invalid.

Nodes of length 1 cannot use tags 2..4. Tree decisions are made bottom-up using exact costs. Literal costs 3+node_length bits. Constants cost 3; sharing costs 3+first_child_cost; splitting costs 3+both_child_costs. Ties favor literal. Equality/complement tests are exact byte comparisons of Boolean values. There are no hashes, learned functions, fitted predictors, residuals or external references. All tile trees are bit-concatenated and padded only at end of the block. Decoder checks that last-tile unused positions reconstruct as zero.

## Alternative D: ORDER — reversible multiset sorting experiment

ALTS mode 4. Tiles have up to 64 source bytes. Count every symbol. Store uint8 distinct-count, then pairs (uint8 symbol, uint8 count) in strictly increasing symbol order. Counts must be positive and sum to tile size q. They completely specify the sorted multiset.

The number of unique orders is T=q!/product(count[s]!). Store the original order's lexicographic rank R in ceil(bit_length(T-1)/8) little-endian bytes. Thus no permutation information is hidden. For each next original symbol v, let B=sum(count[s] for s<v), and remaining length m. Add T*B/m to rank, then set T=T*count[v]/m and decrement count[v]. Every branch count is integral. For decoding, consider symbols with positive count in increasing order. Branch size is T*count[v]/m. Subtract whole branch sizes until rank lies inside one branch; output its symbol, replace T with branch size, and decrement its count.

Unsigned 512-bit arithmetic is implemented locally as 16 uint32 limbs. 64! fits below 2^296, so arithmetic and temporary products fit. Multinomial totals are computed by exact small-integer multiply/divide steps, without external bignum code. Division is integer division at each step. ORDER is also combinatorial, related mathematically to SUBSET; it is an additional negative control, not counted as one of the three independent families. The independent families are subset counting, vector-space coordinates and recursive truth-table factorization.

## Complexity and scope

Let N be input bytes and B=65536. With fixed tile sizes, fixed alphabet size and bounded candidate count, all implementations are O(N) in total work and O(B) memory. Constants differ substantially. More explicitly: surface fitting is O(N*8*log2(256)) per lag; SPAN elimination is O(number_of_vectors * word_bits) per candidate, with word_bits<=64; FOLD planning is O(N*log2(2048)); ORDER uses O(N*256*16) bounded-limb work in its direct loops, often very slow despite linear asymptotics. SUBSET has O(8N) scans and unranking steps plus a constant 65x65 initialization.

These are finite, format-independent reversible representations with compressible subfamilies. None creates redundancy in uniformly distributed arbitrary objects. An invertible transform preserves the cardinality of its input set; savings must come from a shorter description of the transformed object, with all structure and ordering data included. There is no evidence here that these mechanisms exploit meaningful remaining redundancy inside modern compressed media or archives.

## Follow-up: FRNT coordinate and symmetry experiments

FRNT streams use ASCII `FRNT` plus version bytes 01 00 00 00 and the same block framing/checksum/termination as above. Mode 0 remains raw. Each alternative must beat N raw body bytes, including its own parameters, or it falls back to raw. No extension or format-specific parsing occurs in the codecs.

Mode 1, ORBIT: partition a block into complete little-endian uint64 words plus a raw byte tail. For every word x, find the numerically smallest word among its 64 cyclic right rotations and their bitwise complements. Store the chosen canonical word c, a rotation r in 0..63 and complement flag f; c=rotate_right(x,r) XOR (f?all_ones:0). Ties choose the first strictly smaller candidate encountered by increasing rotation, testing the uncomplemented form first. Build a sorted unique dictionary of canonical words. Body: uint16 dictionary size D (1..floor(N/8)), D little-endian uint64 dictionary entries, then for each word an index in bit_length(D-1) bits and an orientation in 7 bits (rotation in bits 0..5, complement in bit 6). Byte-pad at end of these bit fields, then append N mod 8 raw bytes. Reconstruct x=rotate_left(dictionary[index],r) XOR complement. Dictionary data, all indices and every orientation are charged. This is symmetry-class dictionary coding, not a claim of a fundamentally new compression theory.

Mode 2, ODD: try multiplying every complete little-endian uint16 source word by each A in {3,5,17,257,65521}, modulo 65536, leaving an odd trailing byte unchanged. Encode the entire transformed byte vector with SUBSET. Body: uint16 multiplier A, then SUBSET body. Select the smallest complete body. Decode by multiplying decoded words by the inverse of A modulo 65536. Every odd A has an inverse; four iterations inv=inv*(2-A*inv) modulo 65536 starting at inv=1 yield it. Multiplication is nonlinear with respect to binary XOR because of carries, so it probes dependencies that linear subspace factorization alone cannot express. It is an invertible coordinate transform followed by an existing experimental coder, not an independently compressive map.

Mode 3, SUM: for K in {4,16,64}, arrange the first q*K input bytes as q=floor(N/K) rows of K bytes. Replace the last byte coordinate of each row with the modulo-256 sum of every byte in that row. Serialize first column, then second, through column K-2, then the sum column; append the unchanged N mod K tail. SUBSET-encode that complete vector. Body: uint8 K, then SUBSET body. Decoder restores each row's last byte as stored sum minus its first K-1 bytes modulo 256. K and every sum are stored. This tests whether a global additive constraint coordinate has a more compact distribution; a uniformly distributed row still requires all its information.

Mode 4, DIRECT ablation: same dictionary representation as ORBIT, but canonical words are just original words and no orientation bits are present. This tests whether ORBIT's benefit actually needs symmetry reduction rather than ordinary repeated-word references.

Mode 5, TRANSPOSE ablation: same layout as SUM, but the last column stores the original last byte, not a sum. It is simply a reversible axis permutation followed by SUBSET. This isolates layout locality from the sum constraint.

FRNT memory is bounded by a 64 KiB source block plus candidate/dictionary buffers. ORBIT is O((N/8)*64 + (N/8)*log(8192)) work with fixed-size blocks. DIRECT removes the 64-rotation scan. ODD and SUM use fixed numbers of O(N) transforms and SUBSET passes. No inverse requires search, brute force, training or floating-point arithmetic. Boundary correctness tests may use constructed inputs; performance comparisons in the follow-up use only existing, unmodified assets and binaries.
