--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object without __toString() fails every filter
--FILE--
<?php
enum Suit { case Hearts; }
class Named { public function __toString(): string { return 'named@example.com'; } }

// An object with no __toString() fails every filter before it runs -- the
// callback filter included, whose callable is never called.
$called = false;
foreach (['stdClass' => new stdClass, 'enum' => Suit::Hearts, 'closure' => fn() => 1] as $label => $obj) {
    echo $label, ": ",
        json_encode(filter_var($obj, FILTER_DEFAULT)), " ",
        json_encode(filter_var($obj, FILTER_VALIDATE_EMAIL, FILTER_NULL_ON_FAILURE)), " ",
        json_encode(filter_var($obj, FILTER_VALIDATE_INT, ['options' => ['default' => -1]])), " ",
        json_encode(filter_var($obj, FILTER_CALLBACK, ['options' => function ($v) use (&$called) { $called = true; return 'seen'; }])), " ",
        json_encode(filter_var($obj, FILTER_DEFAULT, FILTER_FORCE_ARRAY)), "\n";
}
var_dump($called);
var_dump(filter_var_array(['o' => new stdClass, 'n' => new Named], FILTER_VALIDATE_EMAIL));
try {
    filter_var(Suit::Hearts, FILTER_VALIDATE_INT, FILTER_THROW_ON_FAILURE);
} catch (Filter\FilterFailedException $e) {
    echo $e->getMessage(), "\n";
}
// A Stringable object is filtered as its string.
var_dump(filter_var(new Named, FILTER_VALIDATE_EMAIL));
--EXPECT--
stdClass: false null -1 false [false]
enum: false null -1 false [false]
closure: false null -1 false [false]
bool(false)
array(2) {
  ["o"]=>
  bool(false)
  ["n"]=>
  string(17) "named@example.com"
}
filter validation failed: object of type Suit has no __toString() method
string(17) "named@example.com"
