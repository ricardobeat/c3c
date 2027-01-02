// Used by ci_tests.sh: the objects of two compilations with the files in different order must be
// interchangeable, so the names of lambdas may not depend on the order.
module lambda_mix;
import std::io;

fn int main()
{
	int one = one_result();
	int two = two_result();
	io::printfn("lambda_mix: %s %s", one, two);
	return one == 101 && two == 102 ? 0 : 1;
}

module lambda_mix::shared;

alias IntFn = fn int();

macro IntFn pick(int $value) => fn int() => $value;
