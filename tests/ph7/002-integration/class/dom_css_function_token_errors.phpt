--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom querySelectorAll(): a name the ( follows is lexbor's function token, named with it; each not-supported name has one spelling, bare or functional
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR);
foreach (['::foo(x)', '::nth-child(1)', ':foo(x)', '::before(x)', ':before(x)', '::not(p)', 'p::bar(', ':bogus(1)', '::is(p)',
  ':scope(x)', ':lang(en)', ':lang', ':dir(ltr)', ':nth-col(1)', ':hover(x)', ':checked(x)', ':first-line(x)', '::first-line(x)',
  ':root(x)', ':empty(', 'p:foo(', '::placeholder(x)', 'a:link(x)', ':blank(x)', 'p > :foo(a)', ':not(:foo(x))', ':is(::bar(x))',
  '#a(b)', '.c(d)', 'p(', '[x(]', '::lexbor-contains("x")'] as $s) {
  try { echo "$s => ", $d->querySelectorAll($s)->length, "\n"; } catch (Throwable $e) { echo "$s => ", $e->getMessage(), "\n"; }
}
--EXPECT--
::foo(x) => ::foo(x) => Invalid selector (Selectors. Unexpected token: foo()
::nth-child(1) => ::nth-child(1) => Invalid selector (Selectors. Unexpected token: nth-child()
:foo(x) => :foo(x) => Invalid selector (Selectors. Unexpected token: foo()
::before(x) => ::before(x) => Invalid selector (Selectors. Unexpected token: before()
:before(x) => :before(x) => Invalid selector (Selectors. Unexpected token: before()
::not(p) => ::not(p) => Invalid selector (Selectors. Unexpected token: not()
p::bar( => p::bar( => Invalid selector (Selectors. Unexpected token: bar()
:bogus(1) => :bogus(1) => Invalid selector (Selectors. Unexpected token: bogus()
::is(p) => ::is(p) => Invalid selector (Selectors. Unexpected token: is()
:scope(x) => :scope(x) => Invalid selector (Selectors. Unexpected token: scope()
:lang(en) => :lang(en) => Invalid selector (Selectors. Not supported: lang)
:lang => :lang => Invalid selector (Selectors. Unexpected token: lang)
:dir(ltr) => :dir(ltr) => Invalid selector (Selectors. Not supported: dir)
:nth-col(1) => :nth-col(1) => Invalid selector (Selectors. Not supported: nth-col)
:hover(x) => :hover(x) => Invalid selector (Selectors. Unexpected token: hover()
:checked(x) => :checked(x) => Invalid selector (Selectors. Unexpected token: checked()
:first-line(x) => :first-line(x) => Invalid selector (Selectors. Unexpected token: first-line()
::first-line(x) => ::first-line(x) => Invalid selector (Selectors. Unexpected token: first-line()
:root(x) => :root(x) => Invalid selector (Selectors. Unexpected token: root()
:empty( => :empty( => Invalid selector (Selectors. Unexpected token: empty()
p:foo( => p:foo( => Invalid selector (Selectors. Unexpected token: foo()
::placeholder(x) => ::placeholder(x) => Invalid selector (Selectors. Unexpected token: placeholder()
a:link(x) => a:link(x) => Invalid selector (Selectors. Unexpected token: link()
:blank(x) => :blank(x) => Invalid selector (Selectors. Unexpected token: blank()
p > :foo(a) => p > :foo(a) => Invalid selector (Selectors. Unexpected token: foo()
:not(:foo(x)) => :not(:foo(x)) => Invalid selector (Selectors. Unexpected token: foo()
:is(::bar(x)) => :is(::bar(x)) => Invalid selector (Selectors. Unexpected token: bar()
#a(b) => #a(b) => Invalid selector (Selectors. Unexpected token: ()
.c(d) => .c(d) => Invalid selector (Selectors. Unexpected token: c()
p( => p( => Invalid selector (Selectors. Unexpected token: p()
[x(] => [x(] => Invalid selector (Selectors. Unexpected token: x()
::lexbor-contains("x") => ::lexbor-contains("x") => Invalid selector (Selectors. Unexpected token: lexbor-contains()
