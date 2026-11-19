--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\TokenList iteration walks php's token set: holes, appends and rebuilds
--FILE--
<?php
function run($label, $class, $body) {
  $d = Dom\XMLDocument::createFromString('<r class="' . $class . '"/>');
  $e = $d->documentElement; $l = $e->classList;
  $out = [];
  $i = 0;
  foreach ($l as $k => $v) { $out[] = "$k=$v"; $body($l, $e, $i++); if ($i > 40) { $out[] = '...'; break; } }
  echo str_pad($label, 26), implode(' ', $out), "  -> '", $e->getAttribute('class'), "'\n";
}
run('remove ahead', 'A B C D E F', fn($l, $e, $i) => $i == 0 ? $l->remove('C') : null);
run('remove current', 'A B C D E F', fn($l, $e, $i) => $i == 1 ? $l->remove('B') : null);
run('remove behind', 'A B C D E F', fn($l, $e, $i) => $i == 2 ? $l->remove('A') : null);
run('remove last two', 'A B C D', fn($l, $e, $i) => $i == 1 ? $l->remove('C', 'D') : null);
run('add each step', 'A B', fn($l, $e, $i) => $i < 12 ? $l->add("n$i") : null);
run('remove+add compaction', 'A B C D E F G H', fn($l, $e, $i) => $i == 1 ? ($l->remove('A') ?? $l->add('X', 'Y')) : null);
run('holes then fill', 'A B C D E F G', fn($l, $e, $i) => $i == 3 ? ($l->remove('A', 'B') ?? $l->add('P', 'Q', 'R')) : null);
run('toggle off/on', 'A B C D', fn($l, $e, $i) => $i == 1 ? ($l->toggle('B') ?: $l->toggle('B')) : null);
run('toggle force noop', 'A B C', fn($l, $e, $i) => $i == 0 ? $l->toggle('B', true) : null);
run('replace rename', 'A B C', fn($l, $e, $i) => $i == 0 ? $l->replace('B', 'Z') : null);
run('replace missing', 'A B C', fn($l, $e, $i) => $i == 0 ? $l->replace('Q', 'Z') : null);
run('setAttribute', 'A B C D', fn($l, $e, $i) => $i == 1 ? $e->setAttribute('class', 'P Q R S T') : null);
run('value write', 'A B C D', fn($l, $e, $i) => $i == 2 ? $l->value = 'X' : null);
run('remove attr', 'A B C', fn($l, $e, $i) => $i == 0 ? $e->removeAttribute('class') : null);
run('same value rewrite', 'A  B C', fn($l, $e, $i) => $i == 0 ? $l->value = 'A  B C' : null);
run('dupes', 'A A B B C', fn($l, $e, $i) => $i == 0 ? $l->remove('A') : null);
run('remove all', 'A B C', fn($l, $e, $i) => $i == 0 ? $l->remove('A', 'B', 'C') : null);
run('empty then add', 'A', fn($l, $e, $i) => $i == 0 ? ($l->remove('A') ?? $l->add('B')) : null);
echo "-- InternalIterator\n";
$d = Dom\XMLDocument::createFromString('<r class="A B C D"/>'); $l = $d->documentElement->classList;
$it = $l->getIterator();
var_dump($it->valid(), $it->key(), $it->current());
$l->remove('A');
var_dump($it->valid(), $it->key(), $it->current());
$it->next(); var_dump($it->key(), $it->current());
$it->next(); var_dump($it->key(), $it->current(), $it->valid());
$l->add('E'); var_dump($it->key(), $it->current());
$it->next(); $it->next(); var_dump($it->key(), $it->current(), $it->valid());
$it->rewind(); var_dump($it->key(), $it->current());
echo "-- two loops\n";
$l->value = 'A B C';
foreach ($l as $k => $v) { foreach ($l as $k2 => $v2) { echo "$k$v/$k2$v2 "; } if ($k == 0) $l->remove('B'); }
echo "\n";
echo "-- a rebuilt set under a held iterator\n";
$l->value = 'A B C D';
$it = $l->getIterator();
$it->next();
$l->value = 'X Y Z';
var_dump($it->key(), $it->current());
$it->rewind();
var_dump($it->key(), $it->current());
$l->value = '';
var_dump($it->key(), $it->current(), $it->valid());
--EXPECT--
remove ahead              0=A 1=B 2=D 3=E 4=F  -> 'A B D E F'
remove current            0=A 1=B 1=C 2=D 3=E 4=F  -> 'A C D E F'
remove behind             0=A 1=B 2=C 2=D 3=E 4=F  -> 'B C D E F'
remove last two           0=A 1=B  -> 'A B'
add each step             0=A 1=B 2=n0 3=n1 4=n2 5=n3 6=n4 7=n5 8=n6 9=n7 10=n8 11=n9 12=n10 13=n11  -> 'A B n0 n1 n2 n3 n4 n5 n6 n7 n8 n9 n10 n11'
remove+add compaction     0=A 1=B 2=D 3=E 4=F 5=G 6=H 7=X 8=Y  -> 'B C D E F G H X Y'
holes then fill           0=A 1=B 2=C 3=D 4=G 5=P 6=Q 7=R  -> 'C D E F G P Q R'
toggle off/on             0=A 1=B 1=C 2=D 3=B  -> 'A C D B'
toggle force noop         0=A 1=B 2=C  -> 'A B C'
replace rename            0=A 1=Z 2=C  -> 'A Z C'
replace missing           0=A 1=B 2=C  -> 'A B C'
setAttribute              0=A 1=B 2=R 3=S 4=T  -> 'P Q R S T'
value write               0=A 1=B 2=C  -> 'X'
remove attr               0=A  -> ''
same value rewrite        0=A 1=B 2=C  -> 'A  B C'
dupes                     0=A 0=B 1=C  -> 'B C'
remove all                0=A  -> ''
empty then add            0=A  -> 'B'
-- InternalIterator
bool(true)
int(0)
string(1) "A"
bool(true)
int(0)
string(1) "B"
int(1)
string(1) "C"
int(2)
string(1) "D"
bool(true)
int(2)
string(1) "D"
int(4)
NULL
bool(false)
int(0)
string(1) "B"
-- two loops
0A/0A 0A/1B 0A/2C 1C/0A 1C/1C 
-- a rebuilt set under a held iterator
int(1)
string(1) "Y"
int(0)
string(1) "X"
int(0)
NULL
bool(false)
