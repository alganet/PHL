--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize(): each allowed_classes member is a string or a Stringable, and must spell a class name
--FILE--
<?php
/* php takes each member of the allowed_classes list as a string -- an
 * object through its __toString() (one without it is the cast's Error) --
 * and refuses one with a byte no class name may hold ("must be an array of
 * class names, \" whitespace \" given", a ValueError). Anything else is the
 * TypeError naming its type. This engine refused every object, and accepted
 * any string, so a typo in the list silently disallowed the class. */
class AcmFoo { public $x = 'bar'; }
class AcmName { public function __toString(): string { echo "  __toString()\n"; return 'AcmFoo'; } }
$acmPayload = serialize([new AcmFoo, new stdClass]);
$acmLists = [
    [new AcmName],
    ['AcmFoo'],
    [' whitespace '],
    ["name\nwith newline"],
    ['$dollars'],
    ['AcmFoo', new stdClass],
    ['AcmFoo', 5],
    ['acmfoo', '1abc', ''],
];
foreach ($acmLists as $acmList) {
    try {
        $acmOut = unserialize($acmPayload, ['allowed_classes' => $acmList]);
        echo json_encode(array_map('get_class', $acmOut)), "\n";
    } catch (Throwable $acmErr) {
        echo get_class($acmErr), ': ', $acmErr->getMessage(), "\n";
    }
}
?>
--EXPECT--
  __toString()
["AcmFoo","__PHP_Incomplete_Class"]
["AcmFoo","__PHP_Incomplete_Class"]
ValueError: unserialize(): Option "allowed_classes" must be an array of class names, " whitespace " given
ValueError: unserialize(): Option "allowed_classes" must be an array of class names, "name
with newline" given
ValueError: unserialize(): Option "allowed_classes" must be an array of class names, "$dollars" given
Error: Object of class stdClass could not be converted to string
TypeError: unserialize(): Option "allowed_classes" must be an array of class names, int given
["AcmFoo","__PHP_Incomplete_Class"]
