--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An option, optgroup or hr in a select that leaves an option open past the implied end tags is reported
--FILE--
<?php
foreach (["<select><form><option>", "<select><option><form><option>", "<select><form>x", "<select><form></select>", "<select><form><optgroup>", "<form><select><form><option>", "<select><form><form><option>", "<select><form><input>", "<select><form></form><option>", "<select><option><b><option>", "<select><option><div><option>", "<select><option><span><optgroup>", "<select><optgroup><option><p><option>", "<select><option><option>", "<option><div><option>", "<select><option><form><optgroup>", "<select><option><form><hr>", "<div><option><span><option>", "<select><option><svg><option>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<select><form><option>"
  <!DOCTYPE html><html><head></head><body><select><form><option></option></form></select></body></html>
  
"<select><option><form><option>"
  <!DOCTYPE html><html><head></head><body><select><option><form><option></option></form></option></select></body></html>
  unknown error 45-50
"<select><form>x"
  <!DOCTYPE html><html><head></head><body><select><form>x</form></select></body></html>
  
"<select><form><\/select>"
  <!DOCTYPE html><html><head></head><body><select><form></form></select></body></html>
  unexpected-element-in-open-elements-stack 38-43
"<select><form><optgroup>"
  <!DOCTYPE html><html><head></head><body><select><form><optgroup></optgroup></form></select></body></html>
  
"<form><select><form><option>"
  <!DOCTYPE html><html><head></head><body><form><select><option></option></select></form></body></html>
  unexpected-token 37-40
"<select><form><form><option>"
  <!DOCTYPE html><html><head></head><body><select><form><option></option></form></select></body></html>
  unexpected-token 37-40
"<select><form><input>"
  <!DOCTYPE html><html><head></head><body><select><form></form></select><input></body></html>
  unknown error 37-41
"<select><form><\/form><option>"
  <!DOCTYPE html><html><head></head><body><select><form></form><option></option></select></body></html>
  
"<select><option><b><option>"
  <!DOCTYPE html><html><head></head><body><select><option><b><option></option></b></option></select></body></html>
  unknown error 42-47
"<select><option><div><option>"
  <!DOCTYPE html><html><head></head><body><select><option><div><option></option></div></option></select></body></html>
  unknown error 44-49
"<select><option><span><optgroup>"
  <!DOCTYPE html><html><head></head><body><select><option><span><optgroup></optgroup></span></option></select></body></html>
  unknown error 45-52
"<select><optgroup><option><p><option>"
  <!DOCTYPE html><html><head></head><body><select><optgroup><option><p></p></option><option></option></optgroup></select></body></html>
  
"<select><option><option>"
  <!DOCTYPE html><html><head></head><body><select><option></option><option></option></select></body></html>
  
"<option><div><option>"
  <!DOCTYPE html><html><head></head><body><option><div><option></option></div></option></body></html>
  
"<select><option><form><optgroup>"
  <!DOCTYPE html><html><head></head><body><select><option><form><optgroup></optgroup></form></option></select></body></html>
  unknown error 45-52
"<select><option><form><hr>"
  <!DOCTYPE html><html><head></head><body><select><option><form><hr></form></option></select></body></html>
  unknown error 45-46
"<div><option><span><option>"
  <!DOCTYPE html><html><head></head><body><div><option><span><option></option></span></option></div></body></html>
  
"<select><option><svg><option>"
  <!DOCTYPE html><html><head></head><body><select><option><svg><option></option></svg></option></select></body></html>
  
