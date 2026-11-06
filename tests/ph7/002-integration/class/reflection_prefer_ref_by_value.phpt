--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A prefer-reference builtin parameter can be passed by value
--FILE--
<?php
function mine(&$ref, $val) {}
foreach (['extract', 'array_multisort', 'sort', 'preg_match', 'mine'] as $fn) {
    foreach ((new ReflectionFunction($fn))->getParameters() as $p) {
        printf("%-16s $%-8s by-ref=%-3s by-value=%s\n", $fn, $p->getName(),
            $p->isPassedByReference() ? 'yes' : 'no', $p->canBePassedByValue() ? 'yes' : 'no');
    }
}
?>
--EXPECT--
extract          $array    by-ref=yes by-value=yes
extract          $flags    by-ref=no  by-value=yes
extract          $prefix   by-ref=no  by-value=yes
array_multisort  $array    by-ref=yes by-value=yes
array_multisort  $rest     by-ref=yes by-value=yes
sort             $array    by-ref=yes by-value=no
sort             $flags    by-ref=no  by-value=yes
preg_match       $pattern  by-ref=no  by-value=yes
preg_match       $subject  by-ref=no  by-value=yes
preg_match       $matches  by-ref=yes by-value=no
preg_match       $flags    by-ref=no  by-value=yes
preg_match       $offset   by-ref=no  by-value=yes
mine             $ref      by-ref=yes by-value=no
mine             $val      by-ref=no  by-value=yes
