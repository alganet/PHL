--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: content fostered out of a template's table goes into the template
--DESCRIPTION--
Text or an element the table modes foster out goes before the table -- or,
when a template is open above the nearest table, after the template's last
child: `<template><tr>x` holds the row and then the x, not an x inside the
row. A real table inside the template fosters before itself as usual.
--FILE--
<?php
foreach (["<template><tr>x</template>", "<template><tr><input><div>y</template>", "<template><tbody><input><option>", "<template><tr>\0<!--c-->", "<table><template><tr>x</template></table>", "<div><td><template><tr>x", "<template><tr>a<td>b</td>c</template>", "<template><table>x</table></template>", "<template><tr><b>z</template>", "<template><td>q<tr>"] as $c) {
  echo str_pad(json_encode($c), 46), substr(Dom\HTMLDocument::createFromString("<!doctype html><body>$c", LIBXML_NOERROR)->saveHtml(), 34, -14), "\n";
}

--EXPECT--
"<template><tr>x<\/template>"                 <body><template><tr></tr>x</template>
"<template><tr><input><div>y<\/template>"     <body><template><tr></tr><input><div>y</div></template>
"<template><tbody><input><option>"            <body><template><tbody></tbody><input><option></option></template>
"<template><tr>\u0000<!--c-->"                <body><template><tr><!--c--></tr></template>
"<table><template><tr>x<\/template><\/table>" <body><table><template><tr></tr>x</template></table>
"<div><td><template><tr>x"                    <body><div><template><tr></tr>x</template></div>
"<template><tr>a<td>b<\/td>c<\/template>"     <body><template><tr><td>b</td></tr>ac</template>
"<template><table>x<\/table><\/template>"     <body><template>x<table></table></template>
"<template><tr><b>z<\/template>"              <body><template><tr></tr><b>z</b></template>
"<template><td>q<tr>"                         <body><template><td>q</td></template>
