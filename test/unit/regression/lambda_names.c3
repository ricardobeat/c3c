module lambda_names @test;

alias IntFn = fn int();
alias IntFn1 = fn int(int);
alias DoubleFn1 = fn double(double);
struct Foo { int a; long b; }
struct Bar { int a; }

macro IntFn expanded(String $body)
{
	$expand("IntFn f = fn int() => " +++ $body +++ ";");
	return f;
}

// Same position, but the source differs.
fn void expand_source()
{
	IntFn a = expanded("1");
	IntFn b = expanded("2");
	test::eq(a(), 1);
	test::eq(b(), 2);
	test::eq(expanded("1")(), 1);
}

macro double @infer(#f)
{
	IntFn1 a = #f;
	DoubleFn1 b = #f;
	return a(3) + b(1.5);
}

// Same source, but the inferred types differ.
fn void inferred_types()
{
	test::eq(@infer(fn (x) => x * x), 11.25);
}

macro IntFn Foo.make(&self) => fn int() => 1;
macro IntFn Bar.make(&self) => fn int() => 2;

fn void methods()
{
	Foo foo;
	Bar bar;
	test::eq(foo.make()(), 1);
	test::eq(bar.make()(), 2);
}

macro IntFn last_offset($Type)
{
	IntFn f;
	$foreach $m : $Type::members:
		f = fn int() => (int)$m.offset;
	$endforeach
	return f;
}

fn void members()
{
	test::eq(last_offset(Foo)(), 8);
	test::eq(last_offset(Bar)(), 0);
}

macro IntFn pick(int $n, String $label)
{
	$if $label.len > 100: return fn int() => 0; $endif
	return fn int() => $n;
}
IntFn early_a = pick(1, "a");
IntFn early_b = pick(1, "b");
IntFn early_c = pick(2, "b");

macro IntFn call($f) => fn int() => $f() + 1000;

fn void unused_values()
{
	test::eq(early_a(), 1);
	test::eq(early_b(), 1);
	test::eq(early_c(), 2);
	test::eq(call(pick(1, "c"))(), 1001);
	test::eq(call(pick(3, "c"))(), 1003);
	// Differing only in an unused value, they are the same function.
	test::eq((void*)early_a, (void*)early_b);
}

macro IntFn at($data, sz $i) => fn int() => $data[$i];

// Too large to be spelled out in the name.
fn void large_values()
{
	var $a = "";
	$for var $i = 0; $i < 300; $i++: $a = $a +++ "a"; $endfor
	char[*] $x = { [0..4999] = 7 };
	test::eq(at($a +++ "x", 300)(), 'x');
	test::eq(at($a +++ "y", 300)(), 'y');
	test::eq(at({ 1, 2, 3 }, 2)(), 3);
	test::eq((void*)at($a +++ "x", 300), (void*)at($a +++ "x", 300));
}
