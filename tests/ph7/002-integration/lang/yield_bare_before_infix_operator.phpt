--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield followed by an operator no value can start with is a bare yield, the operator's left operand
--FILE--
<?php
function g() {
    var_dump(yield * 2, yield / 2, yield % 2, yield ** 2, yield . "s");
    var_dump(yield == 3, yield === 3, yield <=> 3, yield & 3, yield | 3, yield << 1);
    var_dump(yield && true, yield ?? 9, yield ? "t" : "f", yield ?: "e", yield instanceof stdClass);
    var_dump(yield |> strval(...), yield - 1, yield + 1, yield * 2 + 1);
    var_dump(max(yield * 2, 1), [yield . "x"]);
    yield * 2;
}
$g = g(); $i = 0;
while ($g->valid()) { echo var_export($g->key(), true), "=", var_export($g->current(), true), " "; $g->send(++$i % 4); }
echo "\n";
?>
--EXPECT--
0=NULL 1=NULL 2=NULL 3=NULL 4=NULL int(2)
int(1)
int(1)
int(0)
string(2) "1s"
5=NULL 6=NULL 7=NULL 8=NULL 9=NULL 10=NULL bool(false)
bool(true)
int(-1)
int(1)
int(3)
int(6)
11=NULL 12=NULL 13=NULL 14=NULL 15=NULL bool(false)
int(1)
string(1) "t"
int(3)
bool(false)
16=NULL 17=-1 18=1 19=NULL string(1) "1"
int(2)
int(3)
int(1)
20=NULL 21=NULL int(2)
array(1) {
  [0]=>
  string(2) "2x"
}
22=NULL 
