extends RefCounted
## Target of tests/line_hit_recorder_test.gd: bodies on the block line and trailing comments.


func inline_body() -> int: return 7


func sign_of(x: int) -> int:
	if x > 0:
		return 1
	else: # not positive
		return -1


func inline_else(x: int) -> int:
	if x > 0:
		return 1
	else: return -1


func name_of(x: int) -> String:
	match x:
		0: # zero
			return "zero"
		1: return "one"
		_:
			return "many"
