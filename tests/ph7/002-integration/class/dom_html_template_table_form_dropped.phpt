--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A <form> in a template's table content is dropped, as a table mode drops it with a template open
--FILE--
<?php
foreach (["<button><template><tr><option><form>", "<template><tr><option><form>", "<template><tr><div><form>", "<form><template><tr><form>x", "<template><tbody><span><form>", "<template><caption></caption><b><form>y"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<button><template><tr><option><form>"
  <!DOCTYPE html><html><head></head><body><button><template><tr></tr><option></option></template></button></body></html>
  unexpected-token 53-56
"<template><tr><option><form>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr><option></option></template></body></html>
  unexpected-token 45-48
"<template><tr><div><form>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr><div></div></template></body></html>
  unexpected-token 42-45
"<form><template><tr><form>x"
  <!DOCTYPE html><html><head></head><body><form><template><tr></tr>x</template></form></body></html>
  unexpected-token 43-46
"<template><tbody><span><form>"
  <!DOCTYPE html><html><head></head><body><template><tbody></tbody><span></span></template></body></html>
  unexpected-token 46-49
"<template><caption><\/caption><b><form>y"
  <!DOCTYPE html><html><head></head><body><template><caption></caption><b>y</b></template></body></html>
  unexpected-token 55-58
