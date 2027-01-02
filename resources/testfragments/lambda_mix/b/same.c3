// The other same.c3 has a different type with the same name, at the same position.
module lambda_mix;
import lambda_mix::shared;

struct Local @local { long[4] v; }

macro shared::IntFn reader($ptr) @local => fn int() => *$ptr;

macro shared::IntFn capture(int $n) @local
{
	static int value = $n;
	return shared::wrap(reader(&value));
}

fn int b_result()
{
	Local[2] x;
	Local[2] y = x;
	Local[2] z = x;
	z[1].v[3] = 1;
	int ok = mem::equals(x[..], y[..]) && !mem::equals(x[..], z[..]) ? 100 : 0;
	shared::IntFn[2] readers;
	$for int $i = 0; $i < 2; $i++:
		readers[$i] = capture($i + 2);
	$endfor
	if (readers[0]() != 2 || readers[1]() != 3) return 0;
	return ok + shared::pick(2)();
}
