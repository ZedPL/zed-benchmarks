# bddicken_hello_world - Exact Julia reference matching https://github.com/bddicken/languages/tree/main/hello-world

function run_once()::String
    return "Hello, World!\n"
end

function main()
    warm = parse(Int, get(ENV, "ZED_BENCH_WARM_ITERS", "0"))
    for _ in 1:warm
        run_once()
    end
    t0 = warm > 0 ? time_ns() : UInt64(0)
    out = run_once()
    if warm > 0
        println(stderr, "WARM_NS=", time_ns() - t0)
    end
    print(out)
end

main()
