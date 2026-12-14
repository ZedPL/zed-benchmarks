// bddicken_fibonacci - Exact Go reference matching https://github.com/bddicken/languages/tree/main/fibonacci
//
// Naive recursive fibonacci(n) with early return for n < 2 and two recursive calls.
// Usage: bddicken_fibonacci [N] (default N = 37 -> 24157817)
package main

import (
	"fmt"
	"os"
	"strconv"
)

//go:noinline
func fibonacci(n int32) int32 {
	if n < 2 {
		return n
	}
	return fibonacci(n-1) + fibonacci(n-2)
}

func main() {
	raw := 37
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			raw = v
		}
	}
	if raw < 0 {
		raw = 0
	}
	if raw > 47 {
		raw = 47
	}
	fmt.Printf("%d\n", fibonacci(int32(raw)))
}
