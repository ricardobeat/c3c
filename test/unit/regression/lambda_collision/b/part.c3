// The other files declare the same local names at the same positions, but with different contents.
module lambda_collision;

const int VALUE @local = 4;
struct Local @local { char[4] x; }

fn int helper() @local
{
	CollisionFn f = fn int() { static int count = 4; return count; };
	return f();
}

macro CollisionFn local_macro() @local => fn int() => VALUE;

fn int[4] results_b()
{
	$expand("CollisionFn f = fn int() => VALUE;");
	return { helper(), f(), collision_size(Local)(), local_macro()() };
}
