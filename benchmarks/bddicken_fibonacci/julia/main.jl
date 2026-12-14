# bddicken_fibonacci - Exact Julia reference matching https://github.com/bddicken/languages/tree/main/fibonacci
#
# Naive recursive fibonacci(n) with early return for n < 2 and two recursive calls.
# Usage: julia -O3 main.jl [N] (default N = 37 -> 24157817)

function fibonacci(n::Int)::Int
    if n < 2
        return n
    end
    return fibonacci(n - 1) + fibonacci(n - 2)
end

function main()
    raw = length(ARGS) >= 1 ? something(tryparse(Int, ARGS[1]), 37) : 37
    n = clamp(raw, 0, 47)
    warm = parse(Int, get(ENV, "ZED_BENCH_WARM_ITERS", "0"))
    for _ in 1:warm
        fibonacci(n)
    end
    t0 = warm > 0 ? time_ns() : UInt64(0)
    res = fibonacci(n)
    if warm > 0
        println(stderr, "WARM_NS=", time_ns() - t0)
    end
    println(res)
end

main()
