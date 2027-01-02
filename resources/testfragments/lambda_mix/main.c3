// Used by ci_tests.sh.
module lambda_mix;
import std::io;

fn int main()
{
	int a = a_result();
	int b = b_result();
	io::printfn("lambda_mix: %s %s", a, b);
	return a == 101 && b == 102 ? 0 : 1;
}

module lambda_mix::shared;

alias IntFn = fn int();

macro IntFn pick(int $value) => fn int() => $value;

macro IntFn wrap($fn) => fn int() => $fn();
