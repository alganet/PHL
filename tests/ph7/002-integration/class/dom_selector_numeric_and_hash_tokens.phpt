--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Selectors read numbers and hashes the way the CSS tokenizer does
--DESCRIPTION--
php's selectors are lexbor's, which tokenizes before it parses. A HASH token
is `#` and name characters, so `#1x` and `#-2` are ids it looks up. `.1x` is
ONE dimension token, and a refusal names a numeric token as lexbor writes the
number back -- the shortest digits, ECMAScript's notation (`0.1x`, `1000`,
`1e+21`, `1e-7`) -- with its unit or `%`. After a colon with no name it reads
its recovery: `.`, `#`, `[`, `|`, a space or a combinator is END-OF-FILE, a
quoted string is named whole. Here `#1x` was refused, and the refusals named
END-OF-FILE or a single byte.
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<p id="1x" class="a">x</p><p id="-2">y</p>', LIBXML_NOERROR);
// a HASH token's name may start with a digit or a `-`: lexbor takes it as the id it names
foreach (['#1x', 'p#1x', '#-2', '#1'] as $s) {
    $e = $d->querySelector($s);
    echo "$s: ", $e ? $e->textContent : "null", "\n";
}
// a refusal names the token the CSS tokenizer read: a number as lexbor writes it back
$sels = ['p.1x', 'p.0.1x', '.1', 'p.-1', 'p.a.1b', 'p[1x]', 'p:1x', '1p', 'p .1x',
    'p 1.50', 'p .5', 'p 0005', 'p 1e3', 'p 1E3x', 'p 1e-2', 'p -.5', 'p 1.', 'p 1.5%', 'p 2em', 'p 1e',
    'p 1.5e+2', 'p 1\\41', 'p 1-', 'p 1e21', 'p 1e-7', 'p 0.000001', 'p 1e20',
    // after a colon with no name, lexbor reads its recovery: a few bytes are END-OF-FILE
    'p:.x', 'p:#a', 'p:[a]', 'p:,', 'p:*', 'p: x', 'p:>a', 'p:+a', 'p:~a', 'p:"s"', 'p:@x', 'p::.x', 'p:|a'];
foreach ($sels as $s) {
    try { $d->querySelector($s); echo "$s: ok\n"; }
    catch (DOMException $e) { echo "$s: ", $e->getMessage(), "\n"; }
}
--EXPECT--
#1x: x
p#1x: x
#-2: y
#1: null
p.1x: Invalid selector (Selectors. Unexpected token: 0.1x)
p.0.1x: Invalid selector (Selectors. Unexpected token: 0)
.1: Invalid selector (Selectors. Unexpected token: 0.1)
p.-1: Invalid selector (Selectors. Unexpected token: -1)
p.a.1b: Invalid selector (Selectors. Unexpected token: 0.1b)
p[1x]: Invalid selector (Selectors. Unexpected token: 1x)
p:1x: Invalid selector (Selectors. Unexpected token: 1x)
1p: Invalid selector (Selectors. Unexpected token: 1p)
p .1x: Invalid selector (Selectors. Unexpected token: 0.1x)
p 1.50: Invalid selector (Selectors. Unexpected token: 1.5)
p .5: Invalid selector (Selectors. Unexpected token: 0.5)
p 0005: Invalid selector (Selectors. Unexpected token: 5)
p 1e3: Invalid selector (Selectors. Unexpected token: 1000)
p 1E3x: Invalid selector (Selectors. Unexpected token: 1000x)
p 1e-2: Invalid selector (Selectors. Unexpected token: 0.01)
p -.5: Invalid selector (Selectors. Unexpected token: -0.5)
p 1.: Invalid selector (Selectors. Unexpected token: 1)
p 1.5%: Invalid selector (Selectors. Unexpected token: 1.5%)
p 2em: Invalid selector (Selectors. Unexpected token: 2em)
p 1e: Invalid selector (Selectors. Unexpected token: 1e)
p 1.5e+2: Invalid selector (Selectors. Unexpected token: 150)
p 1\41: Invalid selector (Selectors. Unexpected token: 1A)
p 1-: Invalid selector (Selectors. Unexpected token: 1)
p 1e21: Invalid selector (Selectors. Unexpected token: 1e+21)
p 1e-7: Invalid selector (Selectors. Unexpected token: 1e-7)
p 0.000001: Invalid selector (Selectors. Unexpected token: 0.000001)
p 1e20: Invalid selector (Selectors. Unexpected token: 100000000000000000000)
p:.x: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:#a: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:[a]: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:,: Invalid selector (Selectors. Unexpected token: ,)
p:*: Invalid selector (Selectors. Unexpected token: *)
p: x: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:>a: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:+a: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:~a: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:"s": Invalid selector (Selectors. Unexpected token: "s")
p:@x: Invalid selector (Selectors. Unexpected token: @x)
p::.x: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
p:|a: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
