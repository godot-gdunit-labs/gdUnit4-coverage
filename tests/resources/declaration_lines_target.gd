extends RefCounted
## Target of tests/line_hit_recorder_test.gd: declarations without a value and a match wildcard.

var plain: int
var typed_init := 5
var untyped = 3
@export var exported: int
const C := 1


func pick(x: int) -> String:
	var local: int
	local = x
	match local:
		0:
			return "zero"
		_:
			return "other"


