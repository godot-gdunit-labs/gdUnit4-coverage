extends GdUnitTestSuite
## Example test suite exercising [CoverageDemo] to verify the coverage
## session hook runs during a gdUnit4 test session.


func test_add() -> void:
	var demo := CoverageDemo.new()
	assert_int(demo.add(1, 2)).is_equal(3)


func test_classify_positive() -> void:
	var demo := CoverageDemo.new()
	assert_str(demo.classify(42)).is_equal("positive")


func test_iterate() -> void:

	var demo := CoverageDemo.new()

	demo.loop_it()


func test_describe_one() -> void:
	var demo := CoverageDemo.new()
	assert_str(demo.describe(1)).is_equal("one")


func test_sign_text_positive() -> void:
	var demo := CoverageDemo.new()
	assert_str(demo.sign_text(5)).is_equal("non-negative")


func test_block_function() -> void:
	var demo := CoverageDemo.new()

	demo.code_block()
