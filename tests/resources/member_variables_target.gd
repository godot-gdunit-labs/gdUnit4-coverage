extends RefCounted
## Target of tests/line_hit_recorder_test.gd: member variables without a value.

var untyped
var variant_typed: Variant
var typed: int
var with_value: Variant = 1
var typed_array: Array[int]


func read() -> int:
	var local_untyped
	var local_variant: Variant
	local_untyped = typed + with_value
	return local_untyped
