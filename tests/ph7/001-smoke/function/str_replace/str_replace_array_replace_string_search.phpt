--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
str_replace() and str_ireplace() refuse an array replace for a string search, after coercing the subject
--FILE--
<?php
/* str_replace() and str_ireplace() refuse an ARRAY $replace when $search is
 * a string -- after coercing the subject, as php's parameter parsing does. */
class SrpT { function __toString(): string { echo "  subject converted\n"; return "abc"; } }
foreach ([['b', ['x'], 'abc'], ['b', [], ['abc']], [5, ['x'], 'a5'], ['b', ['x'], new SrpT], [['b'], 'x', 'abc'], [['b'], ['x', 'y'], 'abc']] as [$srpS, $srpR, $srpU]) {
    foreach (['str_replace', 'str_ireplace'] as $srpF) {
        try {
            $srpOut = $srpF($srpS, $srpR, $srpU);
            echo $srpF, ' => ', json_encode($srpOut), "\n";
        } catch (TypeError $e) {
            echo $srpF, ' => ', $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECT--
str_replace => str_replace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
str_ireplace => str_ireplace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
str_replace => str_replace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
str_ireplace => str_ireplace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
str_replace => str_replace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
str_ireplace => str_ireplace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
  subject converted
str_replace => str_replace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
  subject converted
str_ireplace => str_ireplace(): Argument #2 ($replace) must be of type string when argument #1 ($search) is a string
str_replace => "axc"
str_ireplace => "axc"
str_replace => "axc"
str_ireplace => "axc"
