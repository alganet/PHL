--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
End tags inside a template, a select or a table cell report as lexbor reports them
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<template></div></template>", "<template></p></template>", "<template><div></span></div></template>", "<template></td></template>", "<template></table></template>", "<template></body></template>", "<select></div></select>", "<select></p></select>", "<select><option></option></span></select>", "<select></option></select>", "<select></optgroup></select>", "<select><div></select>", "<select><option></select></option>", "<select></td></select>", "<table><tr><td><select></td></select></table>", "<table><tr><td><div></td></table>", "<table><tr><td><select></td></table>", "<table><tr><td><b></td></table>", "<table><tr><td><p></td></table>", "<table><tr><th><span></th></table>", "<table><tr><td><div></tr></table>", "<table><tr><td><div></table>", "<table><tr><td></th></table>"] as $html) {
  echo "== $html\n";
  Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
}
--EXPECTF--
== <template></div></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 28-30 in %s on line 4
== <template></p></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 28 in %s on line 4
== <template><div></span></div></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 33-36 in %s on line 4
== <template></td></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 28-29 in %s on line 4
== <template></table></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 28-32 in %s on line 4
== <template></body></template>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 28-31 in %s on line 4
== <select></div></select>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 26-28 in %s on line 4
== <select></p></select>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 26 in %s on line 4
== <select><option></option></span></select>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 43-46 in %s on line 4
== <select></option></select>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 26-31 in %s on line 4
== <select></optgroup></select>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 26-33 in %s on line 4
== <select><div></select>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-element-in-open-elements-stack in Entity, line: 1, column: 31-36 in %s on line 4
== <select><option></select></option>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 43-48 in %s on line 4
== <select></td></select>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 26-27 in %s on line 4
== <table><tr><td><select></td></select></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 41-42 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 46-51 in %s on line 4
== <table><tr><td><div></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 38-39 in %s on line 4
== <table><tr><td><select></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 41-42 in %s on line 4
== <table><tr><td><b></td></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 36-37 in %s on line 4
== <table><tr><td><p></td></table>
== <table><tr><th><span></th></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 39-40 in %s on line 4
== <table><tr><td><div></tr></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 38-39 in %s on line 4
== <table><tr><td><div></table>

Warning: Dom\HTMLDocument::createFromString(): tree error missing-element-in-open-elements-stack in Entity, line: 1, column: 38-42 in %s on line 4
== <table><tr><td></th></table>

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token in Entity, line: 1, column: 33-34 in %s on line 4
