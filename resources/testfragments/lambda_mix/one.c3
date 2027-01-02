module lambda_mix;
import lambda_mix::shared;

struct Foo @local { int a; }

fn int one_result()
{
	Foo[2] a;
	Foo[2] b = a;
	Foo[2] c = a;
	c[1].a = 1;
	int ok = mem::equals(a[..], b[..]) && !mem::equals(a[..], c[..]) ? 100 : 0;
	return ok + shared::pick(1)();
}
