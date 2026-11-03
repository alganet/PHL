--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
extract() into a variable that is a reference held by a typed property coerces to the type or refuses, and a refusal ends the call
--FILE--
<?php
/* php assigns each extracted value with ZEND_TRY_ASSIGN_COPY: a variable that
 * is a reference held by a typed property takes the value coerced to that
 * type (weak mode), or the TypeError "Cannot assign ... to reference held by
 * property", which ends extract() before the entries after it. This engine
 * stored the value as it came, so an int property held a string. */
class EtrBox {
    public int $i = 0;
    public string $s = '';
    public ?float $f = null;
}
$etrBox = new EtrBox;
$i =& $etrBox->i;
$s =& $etrBox->s;
$f =& $etrBox->f;
var_dump(extract(['s' => 42, 'f' => '1.5', 'i' => '7']));
var_dump($etrBox->i, $etrBox->s, $etrBox->f);
try {
    extract(['s' => 'kept', 'i' => 'not a number', 'f' => 2.5]);
} catch (TypeError $etrErr) {
    echo $etrErr->getMessage(), "\n";
}
var_dump($etrBox->i, $etrBox->s, $etrBox->f);
try {
    extract(['i' => []], EXTR_PREFIX_ALL, 'x');
    extract(['i' => [1]], EXTR_OVERWRITE);
} catch (TypeError $etrErr) {
    echo $etrErr->getMessage(), "\n";
}
?>
--EXPECT--
int(3)
int(7)
string(2) "42"
float(1.5)
Cannot assign string to reference held by property EtrBox::$i of type int
int(7)
string(4) "kept"
float(1.5)
Cannot assign array to reference held by property EtrBox::$i of type int
