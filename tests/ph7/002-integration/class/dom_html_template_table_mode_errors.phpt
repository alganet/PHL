--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The table tags a template's table content drops are named by the mode the template began in
--FILE--
<?php
foreach (["<template><tbody><td>", "<table><tbody><td>", "<template><tbody><th>", "<template><td><td>", "<template><tbody><form><td><td>", "<template><caption><th>", "<template><tbody><tr><input></table>", "<template><tr></table>", "<template><td></table>", "<template><colgroup><td>\0", "<template><colgroup><td>", "<div><template><colgroup><div></colgroup>", "<template><td><colgroup></colgroup>x</div>", "<template><col></colgroup>", "<template><td></td></table>", "<template><td></td></colgroup>", "<template><tr></colgroup>", "<template><tbody></colgroup>", "<template><tbody></table>", "<template><caption></caption></table>", "<template><caption></caption></colgroup>", "<template><tr></tr></table>", "<template><tbody><tr></tr></tbody></table>", "<template><td></td></tbody>", "<template><td></td></tr>", "<template><tr></tr></tbody>", "<template><caption></caption></tbody>", "<template><col></table>", "<template><caption></caption></caption>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<template><tbody><td>"
  <!DOCTYPE html><html><head></head><body><template><tbody><tr><td></td></tr></tbody></template></body></html>
  unexpected-token 40-41
"<table><tbody><td>"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td></td></tr></tbody></table></body></html>
  unexpected-token 37-38
"<template><tbody><th>"
  <!DOCTYPE html><html><head></head><body><template><tbody><tr><th></th></tr></tbody></template></body></html>
  unexpected-token 40-41
"<template><td><td>"
  <!DOCTYPE html><html><head></head><body><template><td></td><td></td></template></body></html>
  
"<template><tbody><form><td><td>"
  <!DOCTYPE html><html><head></head><body><template><tbody><tr><td></td><td></td></tr></tbody></template></body></html>
  unexpected-token 40-43|unexpected-token 46-47
"<template><caption><th>"
  <!DOCTYPE html><html><head></head><body><template><caption></caption><tbody><tr><th></th></tr></tbody></template></body></html>
  unexpected-token 42-43
"<template><tbody><tr><input><\/table>"
  <!DOCTYPE html><html><head></head><body><template><tbody><tr></tr></tbody><input></template></body></html>
  unexpected-closed-token 52-56
"<template><tr><\/table>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  missing-element-in-scope 38-42
"<template><td><\/table>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-closed-token 38-42
"<template><colgroup><td>\u0000"
  <!DOCTYPE html><html><head></head><body><template><colgroup></colgroup><tbody><tr><td></td></tr></tbody></template></body></html>
  unexpected-token 43-44
"<template><colgroup><td>"
  <!DOCTYPE html><html><head></head><body><template><colgroup></colgroup><tbody><tr><td></td></tr></tbody></template></body></html>
  unexpected-token 43-44
"<div><template><colgroup><div><\/colgroup>"
  <!DOCTYPE html><html><head></head><body><div><template><colgroup></colgroup><div></div></template></div></body></html>
  unexpected-closed-token 54-61
"<template><td><colgroup><\/colgroup>x<\/div>"
  <!DOCTYPE html><html><head></head><body><template><td></td>x</template></body></html>
  unexpected-token 37-44|unexpected-closed-token 48-55|unexpected-closed-token 60-62
"<template><col><\/colgroup>"
  <!DOCTYPE html><html><head></head><body><template><col></template></body></html>
  missing-element-in-open-elements-stack 39-46
"<template><td><\/td><\/table>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-token 43-47
"<template><td><\/td><\/colgroup>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-closed-token 43-50
"<template><tr><\/colgroup>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  unexpected-closed-token 38-45
"<template><tbody><\/colgroup>"
  <!DOCTYPE html><html><head></head><body><template><tbody></tbody></template></body></html>
  unexpected-closed-token 41-48
"<template><tbody><\/table>"
  <!DOCTYPE html><html><head></head><body><template><tbody></tbody></template></body></html>
  unexpected-closed-token 41-45
"<template><caption><\/caption><\/table>"
  <!DOCTYPE html><html><head></head><body><template><caption></caption></template></body></html>
  unexpected-closed-token 53-57
"<template><caption><\/caption><\/colgroup>"
  <!DOCTYPE html><html><head></head><body><template><caption></caption></template></body></html>
  unexpected-closed-token 53-60
"<template><tr><\/tr><\/table>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  missing-element-in-scope 43-47
"<template><tbody><tr><\/tr><\/tbody><\/table>"
  <!DOCTYPE html><html><head></head><body><template><tbody><tr></tr></tbody></template></body></html>
  unexpected-closed-token 58-62
"<template><td><\/td><\/tbody>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-closed-token 43-47
"<template><td><\/td><\/tr>"
  <!DOCTYPE html><html><head></head><body><template><td></td></template></body></html>
  unexpected-closed-token 43-44
"<template><tr><\/tr><\/tbody>"
  <!DOCTYPE html><html><head></head><body><template><tr></tr></template></body></html>
  missing-element-in-scope 43-47
"<template><caption><\/caption><\/tbody>"
  <!DOCTYPE html><html><head></head><body><template><caption></caption></template></body></html>
  unexpected-closed-token 53-57
"<template><col><\/table>"
  <!DOCTYPE html><html><head></head><body><template><col></template></body></html>
  missing-element-in-open-elements-stack 39-43
"<template><caption><\/caption><\/caption>"
  <!DOCTYPE html><html><head></head><body><template><caption></caption></template></body></html>
  unexpected-closed-token 53-59
