--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A table mode drops its end tags under an <svg> or a <math> fostered out of the table
--FILE--
<?php
foreach (["<table><svg></td>x", "<table><svg></caption>", "<table><svg></tbody>", "<table><tr><math></tr>y", "<table><td><svg></td>z", "<table><svg></col>", "<table><svg></body>", "<table><svg></html>", "<table><math><mi></td>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<table><svg><\/td>x"
  <!DOCTYPE html><html><head></head><body><svg>x</svg><table></table></body></html>
  unexpected-element-in-open-elements-stack 36-37|unexpected-closed-token 36-37
"<table><svg><\/caption>"
  <!DOCTYPE html><html><head></head><body><svg></svg><table></table></body></html>
  unexpected-element-in-open-elements-stack 36-42|unexpected-closed-token 36-42
"<table><svg><\/tbody>"
  <!DOCTYPE html><html><head></head><body><svg></svg><table></table></body></html>
  unexpected-element-in-open-elements-stack 36-40|unexpected-closed-token 36-40
"<table><tr><math><\/tr>y"
  <!DOCTYPE html><html><head></head><body><math></math>y<table><tbody><tr></tr></tbody></table></body></html>
  unexpected-element-in-open-elements-stack 41-42
"<table><td><svg><\/td>z"
  <!DOCTYPE html><html><head></head><body>z<table><tbody><tr><td><svg></svg></td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-element-in-open-elements-stack 40-41|missing-element-in-open-elements-stack 40-41
"<table><svg><\/col>"
  <!DOCTYPE html><html><head></head><body><svg></svg><table></table></body></html>
  unexpected-element-in-open-elements-stack 36-38|unexpected-closed-token 36-38
"<table><svg><\/body>"
  <!DOCTYPE html><html><head></head><body><svg></svg><table></table></body></html>
  unexpected-element-in-open-elements-stack 36-39|unexpected-closed-token 36-39
"<table><svg><\/html>"
  <!DOCTYPE html><html><head></head><body><svg></svg><table></table></body></html>
  unexpected-element-in-open-elements-stack 36-39|unexpected-closed-token 36-39
"<table><math><mi><\/td>"
  <!DOCTYPE html><html><head></head><body><math><mi></mi></math><table></table></body></html>
  unexpected-element-in-open-elements-stack 41-42|unexpected-closed-token 41-42
