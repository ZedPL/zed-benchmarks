# bddicken_loops - Exact Julia reference matching https://github.com/bddicken/languages/tree/main/loops
#
# 10,000 x 10,000 nested loop (a[i] += j % u; a[i] += r; return a[r]), default u = 40 -> 201027.

function run_loops(u::Int32)::Int32
    r = Int32(((Int64(42) * Int64(1103515245) + Int64(12345)) & Int64(0x7FFFFFFF)) % 10000)
    a = zeros(Int32, 10000)
    @inbounds for i in 1:10000
        for j in Int32(0):Int32(9999)
            a[i] = a[i] + (j % u)
        end
        a[i] += r
    end
    return a[Int(r) + 1]
end

function main()
    raw = length(ARGS) >= 1 ? something(tryparse(Int, ARGS[1]), 40) : 40
    u = Int32(clamp(raw, 1, 10000))
    warm = parse(Int, get(ENV, "ZED_BENCH_WARM_ITERS", "0"))
    for _ in 1:warm
        run_loops(u)
    end
    t0 = warm > 0 ? time_ns() : UInt64(0)
    res = run_loops(u)
    if warm > 0
        println(stderr, "WARM_NS=", time_ns() - t0)
    end
    println(res)
end

main()
