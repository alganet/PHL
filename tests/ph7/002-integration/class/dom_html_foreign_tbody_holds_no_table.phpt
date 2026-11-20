--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A MathML or SVG <tbody> or <tr> fostered out of a table is no table: what follows stays inside it
--FILE--
<?php
foreach (["<table><col><mi><math><tbody><col></dd>", "<table><mi><math><tbody><col>", "<table><math><tbody>x", "<table><svg><tr><td>y", "<table><b><math><thead><tr>z", "<table><svg><table>w"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<table><col><mi><math><tbody><col><\/dd>"
  <!DOCTYPE html><html><head></head><body><mi><math><tbody><col></col></tbody></math></mi><table><colgroup><col></colgroup></table></body></html>
  unexpected-element-in-open-elements-stack 58-59|unexpected-closed-token 58-59
"<table><mi><math><tbody><col>"
  <!DOCTYPE html><html><head></head><body><mi><math><tbody><col></col></tbody></math></mi><table></table></body></html>
  
"<table><math><tbody>x"
  <!DOCTYPE html><html><head></head><body><math><tbody>x</tbody></math><table></table></body></html>
  
"<table><svg><tr><td>y"
  <!DOCTYPE html><html><head></head><body><svg><tr><td>y</td></tr></svg><table></table></body></html>
  
"<table><b><math><thead><tr>z"
  <!DOCTYPE html><html><head></head><body><b><math><thead><tr>z</tr></thead></math></b><table></table></body></html>
  
"<table><svg><table>w"
  <!DOCTYPE html><html><head></head><body><svg></svg><table></table>w<table></table></body></html>
  unexpected-token 35-39|unexpected-token 35-39
