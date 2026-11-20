--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A table tag a template's table content has no scope for is dropped and named as lexbor names it
--FILE--
<?php
foreach (["<template><colgroup><tbody><table>", "<template><tr><col><table> </template></div>", "<template><tr><table>x</template><table>", "<template></colgroup><colgroup><html a=b><table>", "<template><td><table>", "<template><div><table>", "<template><tr><col>", "<template><tr><tbody>", "<template><tr><caption>", "<template><td><tr>", "<template><td><tbody>", "<template><td><col>", "<template><tr><colgroup>", "<template><tr><thead>x", "<template><td></td><tr>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<template><colgroup><tbody><table>"
  <!DOCTYPE html><html><head></head><body><template><colgroup></colgroup><tbody></tbody></template></body></html>
  unexpected-token 50-54
"<template><tr><col><table> <\/template><\/div>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr> </template></body></html>
  missing-element-in-scope 37-39|unexpected-token 42-46|unexpected-closed-token 62-64
"<template><tr><table>x<\/template><table>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr>x</template><table></table></body></html>
  unexpected-token 37-41|characters-in-table-text 46-53
"<template><\/colgroup><colgroup><html a=b><table>"
  <!DOCTYPE html><html><head></head><body><template><colgroup></colgroup></template></body></html>
  unexpected-closed-token 34-41|unexpected-token 54-57|unexpected-token 64-68
"<template><td><table>"
  <!DOCTYPE html><html><head></head><body><template><td><table></table></td></template></body></html>
  
"<template><div><table>"
  <!DOCTYPE html><html><head></head><body><template><div><table></table></div></template></body></html>
  
"<template><tr><col>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  missing-element-in-scope 37-39
"<template><tr><tbody>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  missing-element-in-scope 37-41
"<template><tr><caption>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  missing-element-in-scope 37-43
"<template><td><tr>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-token 37-38
"<template><td><tbody>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-token 37-41
"<template><td><col>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-token 37-39
"<template><tr><colgroup>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  missing-element-in-scope 37-44
"<template><tr><thead>x"
  <!DOCTYPE html><html><head></head><body><template><tr></tr>x</template></body></html>
  missing-element-in-scope 37-41
"<template><td><\/td><tr>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-token 42-43
