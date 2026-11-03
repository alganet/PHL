--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Weak mode never coerces a resource into a scalar type: parameters, returns and typed properties refuse it
--FILE--
<?php
/* php's weak scalar coercion converts null, bool, int, float and string (and a
 * stringable object to string) -- never a resource. This engine cast it like
 * any other value: an int parameter got the resource's number, a string one
 * "Resource id #N", a bool one true, and a typed property stored the same. */
class WncProps {
    public int $i;
    public float $f;
    public string $s;
    public bool $b;
    public ?int $ni;
    public mixed $m;
    public static int $si;
}
class WncWrapper {
    public int $context;
    function stream_open($path, $mode, $options, &$opened_path) { echo "  stream_open\n"; return true; }
}
class WncPromoted {
    public function __construct(public int $x) {}
}
function wnc_int(int $x) { return $x; }
function wnc_string(string $x) { return $x; }
function wnc_bool(bool $x) { return $x; }
function wnc_float(float $x) { return $x; }
function wnc_variadic(int ...$xs) { return $xs; }
function wnc_return_int($x): int { return $x; }
function wnc_return_string($x): string { return $x; }

$wncRes = fopen('php://memory', 'r');
$wncChecks = [
    'int parameter' => fn() => wnc_int($wncRes),
    'string parameter' => fn() => wnc_string($wncRes),
    'bool parameter' => fn() => wnc_bool($wncRes),
    'float parameter' => fn() => wnc_float($wncRes),
    'variadic element' => fn() => wnc_variadic(1, $wncRes),
    'int return' => fn() => wnc_return_int($wncRes),
    'string return' => fn() => wnc_return_string($wncRes),
    'promoted int' => fn() => new WncPromoted($wncRes),
    'static int property' => function () use ($wncRes) { WncProps::$si = $wncRes; },
    'reference to an int property' => function () use ($wncRes) {
        $o = new WncProps;
        $o->i = 1;
        $ref = &$o->i;
        $ref = $wncRes;
    },
    'wrapper int $context' => fn() => fopen('wncwrap://', 'r'),
];
stream_wrapper_register('wncwrap', 'WncWrapper');
foreach (['i', 'f', 's', 'b', 'ni', 'm'] as $wncProp) {
    $wncChecks["property \$$wncProp"] = function () use ($wncRes, $wncProp) {
        $o = new WncProps;
        $o->$wncProp = $wncRes;
        return gettype($o->$wncProp);
    };
}
foreach ($wncChecks as $wncLabel => $wncCheck) {
    try {
        $wncOut = var_export($wncCheck(), true);
    } catch (TypeError $wncErr) {
        $wncOut = $wncErr->getMessage();
    }
    echo "$wncLabel: $wncOut\n";
}
?>
--EXPECTF--
int parameter: wnc_int(): Argument #1 ($x) must be of type int, resource given, called in %s on line %d
string parameter: wnc_string(): Argument #1 ($x) must be of type string, resource given, called in %s on line %d
bool parameter: wnc_bool(): Argument #1 ($x) must be of type bool, resource given, called in %s on line %d
float parameter: wnc_float(): Argument #1 ($x) must be of type float, resource given, called in %s on line %d
variadic element: wnc_variadic(): Argument #2 must be of type int, resource given, called in %s on line %d
int return: wnc_return_int(): Return value must be of type int, resource returned
string return: wnc_return_string(): Return value must be of type string, resource returned
promoted int: WncPromoted::__construct(): Argument #1 ($x) must be of type int, resource given, called in %s on line %d
static int property: Cannot assign resource to property WncProps::$si of type int
reference to an int property: Cannot assign resource to reference held by property WncProps::$i of type int
wrapper int $context: Cannot assign resource to property WncWrapper::$context of type int
property $i: Cannot assign resource to property WncProps::$i of type int
property $f: Cannot assign resource to property WncProps::$f of type float
property $s: Cannot assign resource to property WncProps::$s of type string
property $b: Cannot assign resource to property WncProps::$b of type bool
property $ni: Cannot assign resource to property WncProps::$ni of type ?int
property $m: 'resource'
