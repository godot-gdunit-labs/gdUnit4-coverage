extends RefCounted
## Target of tests/line_hit_recorder_test.gd: property accessors and a multiline signature.

var value: int:
	get:
		return _value
	set(new_value):
		_value = new_value
var inline_value: int:
	get: return 7
var _value := 0


func add(
	amount: int,
) -> int:
	var local
	local = amount
	return local + _value
