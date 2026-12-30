func add(a, b):
	return a + b

func test():
	# Cache the integer operator, reuse it, then change types at the same instruction.
	print(add(2, 3))
	print(add(4, 5))
	print(add(1.25, 2.5))
	print(add("go", "dot"))
	print(add(6, 7))
