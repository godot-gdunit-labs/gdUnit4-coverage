extends RefCounted
## Target of tests/line_hit_recorder_test.gd: multiline lambda bodies inside brackets.


func doubled(values: Array) -> Array:
	return values.map(func(value: int) -> int:
		var result := value * 2
		return result
	)


func call_nested() -> int:
	var total := [0]
	var add := func(amount: int) -> void:
		total[0] += amount
	[1, 2].map(func(value: int) -> int:
		add.call(value)
		return value
	)
	return total[0]
