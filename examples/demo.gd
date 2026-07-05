class_name CoverageDemo
extends RefCounted
## Minimal demo class used by the example test suite to produce coverage data.


func add(a: int, b: int) -> int:
	return a + b


func classify(value: int) -> String:
	if value < 0:
		return "negative"

	if value == 0:
		return "zero"
	return "positive"


func loop_it() -> void:
	for i in 100:
		do_stuff(i)


func do_stuff(val: int) -> int:
	#var x:= val
	# prints(x)
	return val


func describe(value: int) -> String:
	match value:
		0:
			return "zero"
		1:
			return "one"
		_:
			return "many"


# The explicit else is intentional: it exercises the analyzer's else-arm
# branch detection (BRDA arm 1 with a real target line).
# gdstyle:ignore-file=quality/no-else-return
func sign_text(value: int) -> String:
	if value >= 0:
		return "non-negative"
	else:
		return "negative"


func code_block() -> String:
	return (
		"aaa" +
		"bbb" +
		"ccc"
	)
