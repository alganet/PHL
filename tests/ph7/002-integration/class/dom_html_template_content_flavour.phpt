--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a template takes table tags only when its content begins with one
--DESCRIPTION--
A template's first start tag decides its content mode: a table tag (caption,
colgroup, a row group, a row, a cell) makes the template a table context;
anything else -- a <div>, an <input>, even a dropped <head> or <frame> --
makes it a body, where table tags are dropped as anywhere outside a table.
Text before the first tag decides nothing.
--FILE--
<?php
$cases = ["<template><div><colgroup></template>", "<template><div><td>x</template>", "<template><head><td></template>",
          "<template><frame><th></template>", "<template><input><tr></template>", "<template><form><tr></template>",
          "<template><p><caption></template>", "<template><td>x</template>", "<template><tr><td>x</template>",
          "<template><tbody><tr></template>", "<template><caption>c</template>", "<template>x<td></template>",
          "<table><template><input><tr></template></table>"];
foreach ($cases as $c) {
    $html = Dom\HTMLDocument::createFromString("<!doctype html><body>$c", LIBXML_NOERROR)->saveHtml();
    echo str_pad(json_encode($c), 52), substr($html, 34, -15), "\n";
}

--EXPECT--
"<template><div><colgroup><\/template>"             <body><template><div></div></template
"<template><div><td>x<\/template>"                  <body><template><div>x</div></template
"<template><head><td><\/template>"                  <body><template></template
"<template><frame><th><\/template>"                 <body><template></template
"<template><input><tr><\/template>"                 <body><template><input></template
"<template><form><tr><\/template>"                  <body><template><form></form></template
"<template><p><caption><\/template>"                <body><template><p></p></template
"<template><td>x<\/template>"                       <body><template><td>x</td></template
"<template><tr><td>x<\/template>"                   <body><template><tr><td>x</td></tr></template
"<template><tbody><tr><\/template>"                 <body><template><tbody><tr></tr></tbody></template
"<template><caption>c<\/template>"                  <body><template><caption>c</caption></template
"<template>x<td><\/template>"                       <body><template>x<td></td></template
"<table><template><input><tr><\/template><\/table>" <body><table><template><input></template></table
