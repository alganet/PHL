--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An <image> start tag is dropped in every table mode, fostered content and template table content included
--FILE--
<?php
foreach (["<table><image>", "<table><option><image>", "<table><b><image>", "<table><tr><image>", "<table><tbody><div><image>", "<template><tr><image>", "<template><th><p><colgroup><tr><image>", "<template><caption></caption><image>", "<template><image>", "<table><td><image>", "<table><caption><image>", "<template><td><image>", "<table><colgroup><image>", "<select><image>", "<table><select><image>", "<template><colgroup><image>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<table><image>"
  <!DOCTYPE html><html><head></head><body><table></table></body></html>
  unexpected-token 30-34
"<table><option><image>"
  <!DOCTYPE html><html><head></head><body><option></option><table></table></body></html>
  unexpected-token 38-42
"<table><b><image>"
  <!DOCTYPE html><html><head></head><body><b></b><table></table></body></html>
  unexpected-token 33-37
"<table><tr><image>"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr></tr></tbody></table></body></html>
  unexpected-token 34-38
"<table><tbody><div><image>"
  <!DOCTYPE html><html><head></head><body><div></div><table><tbody></tbody></table></body></html>
  unexpected-token 42-46
"<template><tr><image>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  unexpected-token 37-41
"<template><th><p><colgroup><tr><image>"
  <!DOCTYPE html><html><head></head><body><template><th><p></p></th></template></body></html>
  unexpected-token 40-47|unexpected-token 50-51|unexpected-token 54-58
"<template><caption><\/caption><image>"
  <!DOCTYPE html><html><head></head><body><template><caption></caption></template></body></html>
  unexpected-token 52-56
"<template><image>"
  <!DOCTYPE html><html><head></head><body><template><img></template></body></html>
  unexpected-token 33-37
"<table><td><image>"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td><img></td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-token 34-38
"<table><caption><image>"
  <!DOCTYPE html><html><head></head><body><table><caption><img></caption></table></body></html>
  unexpected-token 39-43
"<template><td><image>"
  <!DOCTYPE html><html><head></head><body><template><td><img></td></template></body></html>
  unexpected-token 37-41
"<table><colgroup><image>"
  <!DOCTYPE html><html><head></head><body><table><colgroup></colgroup></table></body></html>
  unexpected-token 40-44
"<select><image>"
  <!DOCTYPE html><html><head></head><body><select><img></select></body></html>
  unexpected-token 31-35
"<table><select><image>"
  <!DOCTYPE html><html><head></head><body><select></select><table></table></body></html>
  unexpected-token 38-42
"<template><colgroup><image>"
  <!DOCTYPE html><html><head></head><body><template><colgroup></colgroup></template></body></html>
  unexpected-token 43-47
