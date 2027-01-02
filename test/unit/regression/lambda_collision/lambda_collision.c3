module lambda_collision;

alias CollisionFn = fn int();

macro CollisionFn collision_size($Type) => fn int() => (int)$Type::size;

// The files declare the same local names at the same positions, but with different contents.
fn void same_name_in_different_files() @test
{
	test::eq(results_one(), (int[4]){ 1, 1, 1, 1 });
	test::eq(results_two(), (int[4]){ 2, 2, 2, 2 });
	test::eq(results_a(), (int[4]){ 3, 3, 3, 3 });
	test::eq(results_b(), (int[4]){ 4, 4, 4, 4 });
}
