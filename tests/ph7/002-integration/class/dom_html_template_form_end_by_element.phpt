--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A </form> with a template open asks for a form element in scope, not the form pointer
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<template><caption><form><frameset></form><button>", "<template><form></form></template>", "<template></form></template>", "<template><form><div></form></template>", "<template><div><form></div></form></template>", "<form></form></form>"] as $html) {
  echo "== $html\n";
  Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
}
--EXPECTF--
== <template><caption><form><frameset></form><button>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token in Entity, line: 1, column: 42-49 in %s on line 4
== <template><form></form></template>
== <template></form></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 28-31 in %s on line 4
== <template><form><div></form></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 39-42 in %s on line 4
== <template><div><form></div></form></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 39-41 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 45-48 in %s on line 4
== <form></form></form>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 31-34 in %s on line 4
