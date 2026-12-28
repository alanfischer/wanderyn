extends "sample_host.gd"
## Every construct in gdsub's subset, once: Godot runs it (run_sample.gd) and so does the C++
## gdsub.py makes of it (sample.cpp), and ../run.sh checks that they print the same.

enum Kind { NONE, SMALL, BIG = 10, HUGE }
enum Dir { NORTH, EAST, SOUTH, WEST }

const LIMIT := 7
const HALF := LIMIT / 2
const STEP_SIZE := 0.25
const START := Dir.EAST
const READY: bool = true
const NOWHERE := Vector3.ZERO
const SKYWARD := Vector3(0.0, 1.5, 0.0)

var count := 0
var total: float = 0.0
var facing: Dir = Dir.NORTH
var place: Vector3
var moved := Vector3.ZERO


func run() -> void:
	for i in range(LIMIT):
		count += i
	out(count)
	for i in range(2, 9, 3): out(i)
	for i in range(5, -6, -2):
		out(i)
	var n := 0
	while true:
		n += 1
		if n % 2 == 0:
			continue
		if n > 9:
			break
		out(n)
	# Integer division and remainder, negative too.
	out(-7 / 2)
	out(-7 % 2)
	out(7 % -3)
	out(HALF)
	out(Kind.HUGE)
	out(Dir.size())
	out(Kind.size())
	facing = START
	for i in range(6):
		facing = turn(facing)
		out(facing)
		out(classify(i * 4))
	total = STEP_SIZE * 3 + 1.5 - STEP_SIZE / 2
	out_real(total)
	out_real(-total)
	out_bool(READY and not (count > 100) or false)
	out_bool(LIMIT >= 7 and LIMIT != 8)
	var big := 5 if count > 3 else -5
	out(big)
	out(fib(15))
	out_real(scaled(3))
	# A minus over a sum, and vectors.
	out(-(count + 2))
	out_real(-(total - 0.5))
	place = corner(1)
	moved = step_toward(place, corner(2), 0.25)
	out_vec(moved)
	out_vec(-(place - moved) * 2.0)
	out_vec(0.5 * (place + corner(3)))
	moved += place
	moved -= corner(4) * STEP_SIZE
	moved *= 3.0
	out_vec(moved)
	out_real((place - moved).length())
	out_real((-place).distance_to(corner(2) + moved))
	out_vec(Vector3.ZERO)
	out_vec(NOWHERE - SKYWARD)
	out_vec(Vector3.UP * 2.5 + Vector3.RIGHT - Vector3.FORWARD * 0.5)
	out_vec(Vector3.DOWN + Vector3.LEFT + Vector3.BACK)
	out_vec(Vector3(place.z, -moved.x, total))
	out_real((place + moved).y)
	if corner(2).y > place.x:
		out_real(corner(3).z)
	if count < 0:
		out(1)
	elif count == 21:
		out(2)
	else:
		out(3)
	match count:
		1, 2, 3:
			out(100)
		21:
			out(200)
		_:
			out(300)


func step_toward(a: Vector3, b: Vector3, part: float) -> Vector3:
	var way := b - a
	return a + way * part


func turn(d: Dir) -> Dir:
	match d:
		Dir.NORTH: return Dir.EAST
		Dir.EAST:
			return Dir.SOUTH
		Dir.SOUTH:
			return Dir.WEST
	return Dir.NORTH


func classify(x: int) -> Kind:
	if x == 0:
		return Kind.NONE
	return Kind.SMALL if x < 10 else Kind.HUGE


func fib(k: int) -> int:
	if k < 2:
		return k
	return fib(k - 1) + fib(k - 2)


func scaled(k: int) -> float:
	var r := STEP_SIZE * k
	r -= 0.125
	return r / 2
