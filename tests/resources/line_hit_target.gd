extends RefCounted
## Target of tests/line_hit_recorder_test.gd: executed and never executed lines.


func compute(x: int) -> int:
	var a := x + 1
	var b := a * 2
	if x > 1000:
		b = -1
	return b


func never_called() -> int:
	return 42
