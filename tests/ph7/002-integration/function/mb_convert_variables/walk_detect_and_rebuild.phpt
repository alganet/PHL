--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_convert_variables(): every string reachable from the variables -- in arrays and in objects' properties of any visibility -- converted from one named encoding, or from the one a list detects over all of them together (8bit included). An array is separated and rebuilt, so a reference element comes back a plain value; an object is converted in place, as often as it is met; a cycle is refused before converting when detecting and after what came first with one name.
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
$h = fn($v) => is_string($v) ? bin2hex($v) : var_export($v, true);

// ONE source name is taken as given: every string reachable is converted, keys are not.
$a = "caf\xc3\xa9";
$b = ['x' => "\xc3\xa9t\xc3\xa9", 2 => 5, "k\xc3\xa9" => ["\xc3\xbc", null, 1.5]];
var_dump(mb_convert_variables('ISO-8859-1', 'UTF-8', $a, $b));
echo $h($a), ' ', $h($b['x']), ' ', $h($b[2]), ' ', implode(',', array_map($h, $b["k\xc3\xa9"])), "\n";

// A LIST is detected over all the strings together, and its answer converts them all.
$c = 'abc'; $d = "\xe9";
var_dump(mb_convert_variables('UTF-8', 'ASCII,UTF-8,ISO-8859-1', $c, $d));
echo $h($c), ' ', $h($d), "\n";
$c = "\xc3\xa9\xc3\xa9\xc3\xa9"; $d = "\xe9";
var_dump(mb_convert_variables('UTF-8', ['UTF-8', 'ISO-8859-1'], $c, $d));
// No string at all, or only empty ones: the first candidate.
$n = 12; $e = '';
var_dump(mb_convert_variables('UTF-8', 'UTF-8,ISO-8859-1', $n), mb_convert_variables('UTF-8', 'auto', $e));
// 8bit is a candidate here (mb_detect_encoding() drops it), scored as ISO-8859-1 is.
foreach (["\xc3", 'abc', "\xc3\xa9"] as $s) {
    foreach (['ASCII,8bit', 'UTF-8,8bit', '8bit,ISO-8859-1', 'ISO-8859-1,8bit', '8bit,binary'] as $l) {
        $v = $s;
        echo $h($s), " $l => ", mb_convert_variables('UTF-8', $l, $v), ' ', $h($v), "\n";
    }
}

// An array is separated: a copy is not touched, and an element that was a
// reference comes back a plain converted value -- the other holder keeps its bytes.
$p = ["\xc3\xa9"]; $q = $p;
mb_convert_variables('ISO-8859-1', 'UTF-8', $p);
echo $h($p[0]), ' ', $h($q[0]), "\n";
$x = "\xc3\xa9"; $arr = [&$x, "\xc3\xa9"];
mb_convert_variables('ISO-8859-1', 'UTF-8', $arr);
echo $h($arr[0]), ' ', $h($arr[1]), ' ', $h($x), "\n";
// The variable itself is written through, though.
$v = "\xc3\xa9"; $rv = &$v;
mb_convert_variables('ISO-8859-1', 'UTF-8', $rv);
echo $h($v), "\n";

// An object is converted in place, every visibility -- and as often as it is met.
#[AllowDynamicProperties]
class K {
    public $a = "\xc3\xa9"; protected $b = "\xc3\xa9"; private $c = "\xc3\xa9"; public $i = 3;
    public array $list = ["\xc3\xa9", ["\xc3\xa9"]];
    public function __construct(public readonly string $r = "\xc3\xa9") {}
    function dump() { return bin2hex($this->a . $this->b . $this->c . $this->r . $this->list[0] . $this->list[1][0]); }
}
$o = new K; $o->dyn = "\xc3\xa9";
var_dump(mb_convert_variables('ISO-8859-1', 'UTF-8', $o));
echo $o->dump(), ' ', $h($o->dyn), ' ', $o->i, "\n";
$s = new stdClass; $s->v = "\xc3\xa9";
mb_convert_variables('ISO-8859-1', 'UTF-8', $s, $s);
echo $h($s->v), "\n";
$s->v = "\xc3\xa9"; $w = [$s, [$s]];
mb_convert_variables('ISO-8859-1', 'UTF-8', $w);
echo $h($s->v), "\n";
$ex = new RuntimeException("\xc3\xa9", 3, new LogicException("\xc3\xa9"));
mb_convert_variables('ISO-8859-1', 'UTF-8', $ex);
echo $h($ex->getMessage()), ' ', $h($ex->getPrevious()->getMessage()), "\n";
// A native class's own state is not a property table php's walk sees.
class AO extends ArrayObject { public $own = "\xc3\xa9"; }
$ao = new AO(["\xc3\xa9"]);
mb_convert_variables('ISO-8859-1', 'UTF-8', $ao);
echo $h($ao->own), ' ', $h($ao[0]), "\n";

// Recursion: refused before anything is converted when detecting...
$r = ["\xc3\xa9"]; $r[] = &$r;
var_dump(mb_convert_variables('ISO-8859-1', 'ASCII,UTF-8', $r));
echo $h($r[0]), "\n";
// ...and after what came first, with one name: the cycle is still there.
$y = "\xc3\xa9"; $z = [&$y, "\xc3\xa9"]; $z[] = &$z;
var_dump(mb_convert_variables('ISO-8859-1', 'UTF-8', $z));
echo $h($z[0]), ' ', $h($z[1]), ' ', $h($y), ' ', count($z), ' ', $h($z[2][1]), "\n";
$ro = new stdClass; $ro->s = "\xc3\xa9"; $ro->self = $ro;
var_dump(mb_convert_variables('ISO-8859-1', 'UTF-8', $ro));
echo $h($ro->s), "\n";
var_dump(mb_convert_variables('ISO-8859-1', 'ASCII,UTF-8', $ro));

// The refusals.
foreach ([['nope', 'UTF-8'], ['UTF-8', 'nope'], ['UTF-8', []], ['UTF-8', '']] as [$to, $from]) {
    try { mb_convert_variables($to, $from, $a); }
    catch (ValueError $e) { echo $e->getMessage(), "\n"; }
}
try { mb_convert_variables('UTF-8', 'UTF-8', 'literal'); }
catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
try { mb_convert_variables('UTF-8', 'UTF-8'); }
catch (ArgumentCountError $e) { echo $e->getMessage(), "\n"; }
// An undefined variable is created, as any by-reference argument is.
var_dump(mb_convert_variables('UTF-8', 'UTF-8', $undef), $undef);
--EXPECT--
string(5) "UTF-8"
636166e9 e974e9 5 fc,NULL,1.5
string(10) "ISO-8859-1"
616263 c3a9
string(10) "ISO-8859-1"
string(5) "UTF-8"
string(5) "ASCII"
c3 ASCII,8bit => 8bit c383
c3 UTF-8,8bit => 8bit c383
c3 8bit,ISO-8859-1 => 8bit c383
c3 ISO-8859-1,8bit => ISO-8859-1 c383
c3 8bit,binary => 8bit c383
616263 ASCII,8bit => ASCII 616263
616263 UTF-8,8bit => UTF-8 616263
616263 8bit,ISO-8859-1 => 8bit 616263
616263 ISO-8859-1,8bit => ISO-8859-1 616263
616263 8bit,binary => 8bit 616263
c3a9 ASCII,8bit => 8bit c383c2a9
c3a9 UTF-8,8bit => UTF-8 c3a9
c3a9 8bit,ISO-8859-1 => 8bit c383c2a9
c3a9 ISO-8859-1,8bit => ISO-8859-1 c383c2a9
c3a9 8bit,binary => 8bit c383c2a9
e9 c3a9
e9 e9 c3a9
e9
string(5) "UTF-8"
e9e9e9e9e9e9 e9 3
3f
3f
e9 e9
e9 c3a9
warning: mb_convert_variables(): Cannot handle recursive references
bool(false)
c3a9
warning: mb_convert_variables(): Cannot handle recursive references
bool(false)
e9 e9 c3a9 3 e9
warning: mb_convert_variables(): Cannot handle recursive references
bool(false)
e9
warning: mb_convert_variables(): Cannot handle recursive references
bool(false)
mb_convert_variables(): Argument #1 ($to_encoding) must be a valid encoding, "nope" given
mb_convert_variables(): Argument #2 ($from_encoding) contains invalid encoding "nope"
mb_convert_variables(): Argument #2 ($from_encoding) must specify at least one encoding
mb_convert_variables(): Argument #2 ($from_encoding) must specify at least one encoding
Error: mb_convert_variables(): Argument #3 ($var) could not be passed by reference
mb_convert_variables() expects at least 3 arguments, 2 given
string(5) "UTF-8"
NULL
