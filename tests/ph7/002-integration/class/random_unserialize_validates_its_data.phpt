--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Random engines and Randomizer refuse an __unserialize() payload php would not write
--FILE--
<?php
use Random\Randomizer;
use Random\Engine\Mt19937;
use Random\Engine\PcgOneseq128XslRr64;
use Random\Engine\Xoshiro256StarStar;

function attempt(string $label, callable $f): void {
    try {
        $f();
        echo "$label: accepted\n";
    } catch (Exception $e) {
        $p = $e->getPrevious();
        echo "$label: ", $e->getMessage(), $p ? " (after " . get_class($p) . ": " . $p->getMessage() . ")" : "", "\n";
    }
}

// Each engine payload is exactly [members, state], and no engine takes a member.
$mt = (new Mt19937(7))->__serialize();
attempt("mt as written", fn() => (new Mt19937(1))->__unserialize($mt));
attempt("mt third entry", fn() => (new Mt19937(1))->__unserialize($mt + [2 => null]));
attempt("mt members not an array", fn() => (new Mt19937(1))->__unserialize([0 => 'x', 1 => $mt[1]]));
attempt("mt named member", fn() => (new Mt19937(1))->__unserialize([['seed' => 1], $mt[1]]));
attempt("mt numbered member", fn() => (new Mt19937(1))->__unserialize([[3 => 1], $mt[1]]));
// The position and the mode are ints, and the mode is one php knows.
foreach (['mode 2' => [625, 2], 'mode "1"' => [625, "1"], 'mode 1.0' => [625, 1.0], 'mode true' => [625, true],
          'position "3"' => [624, "3"], 'position 3.0' => [624, 3.0], 'position 625' => [624, 625], 'mode 1' => [625, 1]] as $label => [$k, $v]) {
    $d = $mt;
    $d[1][$k] = $v;
    attempt("mt $label", fn() => (new Mt19937(1))->__unserialize($d));
}

$xo = (new Xoshiro256StarStar(7))->__serialize();
$zero = $xo;
$zero[1] = array_fill(0, 4, str_repeat('0', 16));
attempt("xoshiro all-zero state", fn() => (new Xoshiro256StarStar(1))->__unserialize($zero));
$one = $zero;
$one[1][2] = '0100000000000000';
attempt("xoshiro one bit set", fn() => (new Xoshiro256StarStar(1))->__unserialize($one));
attempt("xoshiro third entry", fn() => (new Xoshiro256StarStar(1))->__unserialize($xo + [2 => null]));

$pcg = (new PcgOneseq128XslRr64(7))->__serialize();
attempt("pcg state only", fn() => (new PcgOneseq128XslRr64(1))->__unserialize([1 => $pcg[1]]));
$pz = $pcg;
$pz[1] = array_fill(0, 2, str_repeat('0', 16));
attempt("pcg all-zero state", fn() => (new PcgOneseq128XslRr64(1))->__unserialize($pz));

// A Randomizer payload is [members]; its one member is the engine, written once.
$eng = serialize(new PcgOneseq128XslRr64(7));
$r = fn(string $members, int $n = 1) => 'O:17:"Random\Randomizer":' . $n . ':{i:0;a:' . $members . '}';
attempt("randomizer as written", fn() => unserialize($r('1:{s:6:"engine";' . $eng . '}')));
attempt("randomizer second entry", fn() => unserialize('O:17:"Random\Randomizer":2:{i:0;a:1:{s:6:"engine";' . $eng . '}i:1;N;}'));
attempt("randomizer extra member", fn() => unserialize($r('2:{s:6:"engine";' . $eng . 's:4:"mode";i:1;}')));
attempt("randomizer member before engine", fn() => unserialize($r('2:{s:4:"mode";N;s:6:"engine";' . $eng . '}')));
attempt("randomizer numbered member", fn() => unserialize($r('2:{s:6:"engine";' . $eng . 'i:4;i:1;}')));
attempt("randomizer no engine", fn() => unserialize($r('0:{}')));
attempt("randomizer engine not an engine", fn() => unserialize($r('1:{s:6:"engine";O:8:"stdClass":0:{}}')));
attempt("randomizer engine an int", fn() => unserialize($r('1:{s:6:"engine";i:3;}')));
$live = new Randomizer(new Mt19937(7));
attempt("randomizer that holds an engine", fn() => $live->__unserialize([['engine' => new PcgOneseq128XslRr64(7)]]));
echo get_class($live->engine), "\n";
--EXPECT--
mt as written: accepted
mt third entry: Invalid serialization data for Random\Engine\Mt19937 object
mt members not an array: Invalid serialization data for Random\Engine\Mt19937 object
mt named member: Invalid serialization data for Random\Engine\Mt19937 object (after Error: Cannot create dynamic property Random\Engine\Mt19937::$seed)
mt numbered member: Invalid serialization data for Random\Engine\Mt19937 object (after Error: Cannot create dynamic property Random\Engine\Mt19937::$3)
mt mode 2: Invalid serialization data for Random\Engine\Mt19937 object
mt mode "1": Invalid serialization data for Random\Engine\Mt19937 object
mt mode 1.0: Invalid serialization data for Random\Engine\Mt19937 object
mt mode true: Invalid serialization data for Random\Engine\Mt19937 object
mt position "3": Invalid serialization data for Random\Engine\Mt19937 object
mt position 3.0: Invalid serialization data for Random\Engine\Mt19937 object
mt position 625: Invalid serialization data for Random\Engine\Mt19937 object
mt mode 1: accepted
xoshiro all-zero state: Invalid serialization data for Random\Engine\Xoshiro256StarStar object
xoshiro one bit set: accepted
xoshiro third entry: Invalid serialization data for Random\Engine\Xoshiro256StarStar object
pcg state only: Invalid serialization data for Random\Engine\PcgOneseq128XslRr64 object
pcg all-zero state: accepted
randomizer as written: accepted
randomizer second entry: Invalid serialization data for Random\Randomizer object
randomizer extra member: Invalid serialization data for Random\Randomizer object (after Error: Cannot create dynamic property Random\Randomizer::$mode)
randomizer member before engine: Invalid serialization data for Random\Randomizer object (after Error: Cannot create dynamic property Random\Randomizer::$mode)
randomizer numbered member: Invalid serialization data for Random\Randomizer object (after Error: Cannot create dynamic property Random\Randomizer::$4)
randomizer no engine: Invalid serialization data for Random\Randomizer object
randomizer engine not an engine: Invalid serialization data for Random\Randomizer object
randomizer engine an int: Invalid serialization data for Random\Randomizer object
randomizer that holds an engine: Invalid serialization data for Random\Randomizer object (after Error: Cannot modify readonly property Random\Randomizer::$engine)
Random\Engine\Mt19937
