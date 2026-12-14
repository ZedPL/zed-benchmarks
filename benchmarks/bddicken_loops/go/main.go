// bddicken_loops - Exact Go reference matching https://github.com/bddicken/languages/tree/main/loops
//
// 10,000 x 10,000 nested loop (a[i] += j % u; a[i] += r; return a[r]), default u = 40 -> 201027.
package main

import (
	"fmt"
	"os"
	"strconv"
)

//go:noinline
func loops(u int32) int32 {
	r := int32(((int64(42)*1103515245 + 12345) & 0x7FFFFFFF) % 10000)
	var a [10000]int32
	for i := int32(0); i < 10000; i++ {
		for j := int32(0); j < 10000; j++ {
			a[i] = a[i] + j%u
		}
		a[i] += r
	}
	return a[r]
}

func main() {
	raw := 40
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			raw = v
		}
	}
	if raw < 1 {
		raw = 1
	}
	if raw > 10000 {
		raw = 10000
	}
	fmt.Printf("%d\n", loops(int32(raw)))
}
