--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A switch with no case never reads a plain variable subject
--FILE--
<?php
set_error_handler(function ($no, $str) { echo "warning: $str\n"; return true; });
switch ($u1) { default: echo "default only\n"; }
switch ($u2) {}
switch ($u3): default: echo "alternative syntax\n"; endswitch;
function inFunction() { switch ($u4) { default: echo "in a function\n"; } }
inFunction();
switch ($u5) { case 1: echo "one\n"; default: echo "with a case\n"; }
switch ($a[0]) { default: echo "subscript\n"; }
switch (f()) { default: }
function f() { echo "a call still runs\n"; }
--EXPECT--
default only
alternative syntax
in a function
warning: Undefined variable $u5
with a case
warning: Undefined variable $a
warning: Trying to access array offset on null
subscript
a call still runs
