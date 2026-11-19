--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a template whose content starts with <col> holds only columns
--DESCRIPTION--
A <col> as a template's first start tag switches the template to the
column-group mode, with the template -- not a colgroup -- as the current
node. It keeps <col>s, whitespace, comments and nested templates; any other
tag, text and even a doctype is a parse error and dropped, which php's
lexbor names missing-element-in-open-elements-stack (a </col> is
unexpected-closed-token, an <html> the body's unexpected-token).
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (.+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<template><col><div></template>", "<template><col><td></template>", "<template><col><head></template>",
          "<template><col><frameset></template>", "<template><col></div></template>", "<template><col><col></template>",
          "<template><col>x<col></template>", "<template><col> x <col></template>", "<template><col> <!--c--> <col></template>",
          "<template><col><!doctype html></template>", "<template><col><html a=b></template>",
          "<template><col></colgroup></template>", "<template><col></col></template>", "<template><col></template><div>",
          "<template><col><colgroup></template>", "<template><col>\0<col></template>", "<template> <col></template>",
          "<template><!--c--><col><div></template>"];
foreach ($cases as $c) {
    $errs = [];
    $html = Dom\HTMLDocument::createFromString("<!doctype html><body>$c")->saveHtml();
    echo json_encode($c), ": ", implode(' | ', $errs), "\n  ", substr($html, 15), "\n";
}

--EXPECT--
"<template><col><div><\/template>": missing-element-in-open-elements-stack 38-40
  <html><head></head><body><template><col></template></body></html>
"<template><col><td><\/template>": missing-element-in-open-elements-stack 38-39
  <html><head></head><body><template><col></template></body></html>
"<template><col><head><\/template>": missing-element-in-open-elements-stack 38-41
  <html><head></head><body><template><col></template></body></html>
"<template><col><frameset><\/template>": missing-element-in-open-elements-stack 38-45
  <html><head></head><body><template><col></template></body></html>
"<template><col><\/div><\/template>": missing-element-in-open-elements-stack 39-41
  <html><head></head><body><template><col></template></body></html>
"<template><col><col><\/template>": 
  <html><head></head><body><template><col><col></template></body></html>
"<template><col>x<col><\/template>": missing-element-in-open-elements-stack 37
  <html><head></head><body><template><col><col></template></body></html>
"<template><col> x <col><\/template>": missing-element-in-open-elements-stack 37-38
  <html><head></head><body><template><col> <col></template></body></html>
"<template><col> <!--c--> <col><\/template>": 
  <html><head></head><body><template><col> <!--c--> <col></template></body></html>
"<template><col><!doctype html><\/template>": missing-element-in-open-elements-stack 39-45
  <html><head></head><body><template><col></template></body></html>
"<template><col><html a=b><\/template>": unexpected-token 38-41
  <html><head></head><body><template><col></template></body></html>
"<template><col><\/colgroup><\/template>": missing-element-in-open-elements-stack 39-46
  <html><head></head><body><template><col></template></body></html>
"<template><col><\/col><\/template>": unexpected-closed-token 39-41
  <html><head></head><body><template><col></template></body></html>
"<template><col><\/template><div>": 
  <html><head></head><body><template><col></template><div></div></body></html>
"<template><col><colgroup><\/template>": missing-element-in-open-elements-stack 38-45
  <html><head></head><body><template><col></template></body></html>
"<template><col>\u0000<col><\/template>": missing-element-in-open-elements-stack 37
  <html><head></head><body><template><col><col></template></body></html>
"<template> <col><\/template>": 
  <html><head></head><body><template> <col></template></body></html>
"<template><!--c--><col><div><\/template>": missing-element-in-open-elements-stack 46-48
  <html><head></head><body><template><!--c--><col></template></body></html>
