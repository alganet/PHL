--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The block the adoption agency moves out of a formatting element in a table is fostered out of the table
--FILE--
<?php
foreach (["<table><u><button><a></u></span></marquee>", "<table><b><div>x</b>y", "<table><tbody><i><p>x</i>", "<table><tr><s><div></s>z", "<template><tr><u><div></u>", "<table><caption><b><div></b>", "<table><td><b><div></b>", "<table><b><b><div></b>", "<div><table><em><address>t</em></table>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<table><u><button><a><\/u><\/span><\/marquee>"
  <!DOCTYPE html><html><head></head><body><u></u><button><u><a></a></u></button><table></table></body></html>
  unexpected-element-in-open-elements-stack 45|unexpected-element-in-open-elements-stack 45|unexpected-closed-token 49-52|unexpected-closed-token 56-62
"<table><b><div>x<\/b>y"
  <!DOCTYPE html><html><head></head><body><b></b><div><b>x</b>y</div><table></table></body></html>
  unexpected-element-in-open-elements-stack 40
"<table><tbody><i><p>x<\/i>"
  <!DOCTYPE html><html><head></head><body><i></i><p><i>x</i></p><table><tbody></tbody></table></body></html>
  unexpected-element-in-open-elements-stack 45
"<table><tr><s><div><\/s>z"
  <!DOCTYPE html><html><head></head><body><s></s><div><s></s>z</div><table><tbody><tr></tr></tbody></table></body></html>
  unexpected-element-in-open-elements-stack 43
"<template><tr><u><div><\/u>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr><u></u><div><u></u></div></template></body></html>
  unexpected-element-in-open-elements-stack 46
"<table><caption><b><div><\/b>"
  <!DOCTYPE html><html><head></head><body><table><caption><b></b><div><b></b></div></caption></table></body></html>
  unexpected-element-in-open-elements-stack 48
"<table><td><b><div><\/b>"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td><b></b><div><b></b></div></td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-element-in-open-elements-stack 43
"<table><b><b><div><\/b>"
  <!DOCTYPE html><html><head></head><body><b><b></b><div><b></b></div></b><table></table></body></html>
  unexpected-element-in-open-elements-stack 42
"<div><table><em><address>t<\/em><\/table>"
  <!DOCTYPE html><html><head></head><body><div><em></em><address><em>t</em></address><table></table></div></body></html>
  unexpected-element-in-open-elements-stack 50-51
