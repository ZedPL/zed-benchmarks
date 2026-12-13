# levenshtein_dp - Deterministic large-scale Levenshtein edit-distance wavefront
# dynamic programming over two pseudo-random 4-letter (ACGT-like) sequences (Julia).
#
# Classic O(min(m, n)) single-row in-place recurrence with a carried diagonal.
# Usage: julia -O3 main.jl [N] (default N = 1000)

using Printf

const MASK56 = UInt64(0x00FFFFFFFFFFFFFF)
const MAX_N = 100000

@inline function next_rng(state::Int64)::Int64
    return (state * Int64(1103515245) + Int64(12345)) & Int64(0x7FFFFFFF)
end

function run_once(m::Int)
    n = m - m ÷ 4
    a = Vector{UInt8}(undef, m)
    b = Vector{UInt8}(undef, n)
    rng = Int64(42)
    @inbounds for i in 1:m
        rng = next_rng(rng)
        a[i] = UInt8((rng >> 16) & 3)
    end
    @inbounds for j in 1:n
        rng = next_rng(rng)
        b[j] = UInt8((rng >> 16) & 3)
    end

    # row[j + 1] holds D[i][j] for j in 0:n.
    row = Int32.(collect(0:n))
    col_chk = UInt64(n) & MASK56

    @inbounds for i in 1:m
        ai = a[i]
        diag = row[1]
        left = Int32(i)
        row[1] = left
        for j in 1:n
            up = row[j + 1]
            sub = diag + Int32(ai != b[j])
            ins_del = min(up, left) + Int32(1)
            v = min(sub, ins_del)
            row[j + 1] = v
            diag = up
            left = v
        end
        col_chk = (col_chk * UInt64(31) + UInt64(row[n + 1])) & MASK56
    end

    row_chk = UInt64(0)
    @inbounds for v in row
        row_chk = (row_chk * UInt64(31) + UInt64(v)) & MASK56
    end
    return (n, Int(row[n + 1]), row_chk, col_chk)
end

function main()
    raw = length(ARGS) >= 1 ? something(tryparse(Int, ARGS[1]), 0) : 1000
    m = clamp(raw, 4, MAX_N)
    warm = parse(Int, get(ENV, "ZED_BENCH_WARM_ITERS", "0"))
    for _ in 1:warm
        run_once(m)
    end
    t0 = warm > 0 ? time_ns() : UInt64(0)
    n, dist, row_chk, col_chk = run_once(m)
    if warm > 0
        println(stderr, "WARM_NS=", time_ns() - t0)
    end
    @printf("m=%d n=%d dist=%d row_chk=%014x col_chk=%014x\n", m, n, dist, row_chk, col_chk)
end

main()
