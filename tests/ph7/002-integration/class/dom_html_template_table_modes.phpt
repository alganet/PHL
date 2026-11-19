--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: rows, cells and captions inside a template close one another
--DESCRIPTION--
A template whose content began with a table tag runs the table modes with
the template in the table's place: a cell closes at the next cell or row, a
row at the next row, a caption at the next table tag. The mode the template
began in decides what its content may hold -- one that began with a cell
drops a later <tr> or <caption>, one that began with a row a <caption> --
and a row group implies a row under a cell, a caption's table a row group
under a row.
--FILE--
<?php
foreach (["<template><td><td>", "<template><th><td>", "<template><td><tr>", "<template><tr><tr>", "<template><tr><td><td>", "<template><tr><td><tr>", "<template><tbody><tr><tr>", "<template><tbody><td>", "<template><tbody><tbody>", "<template><caption><tbody>", "<template><caption><caption>", "<template><caption><tr>", "<template><td><div><td>", "<template><tr><td><tbody>", "<template><colgroup><tbody>", "<template><td><caption>", "<template><tr><caption>", "<template><td>a</td>b<td>"] as $c) {
  echo str_pad(json_encode($c), 34), substr(Dom\HTMLDocument::createFromString("<!doctype html><body>$c", LIBXML_NOERROR)->saveHtml(), 34, -15), "\n";
}

--EXPECT--
"<template><td><td>"              <body><template><td></td><td></td></template
"<template><th><td>"              <body><template><th></th><td></td></template
"<template><td><tr>"              <body><template><td></td></template
"<template><tr><tr>"              <body><template><tr></tr><tr></tr></template
"<template><tr><td><td>"          <body><template><tr><td></td><td></td></tr></template
"<template><tr><td><tr>"          <body><template><tr><td></td></tr><tr></tr></template
"<template><tbody><tr><tr>"       <body><template><tbody><tr></tr><tr></tr></tbody></template
"<template><tbody><td>"           <body><template><tbody><tr><td></td></tr></tbody></template
"<template><tbody><tbody>"        <body><template><tbody></tbody><tbody></tbody></template
"<template><caption><tbody>"      <body><template><caption></caption><tbody></tbody></template
"<template><caption><caption>"    <body><template><caption></caption><caption></caption></template
"<template><caption><tr>"         <body><template><caption></caption><tbody><tr></tr></tbody></template
"<template><td><div><td>"         <body><template><td><div></div></td><td></td></template
"<template><tr><td><tbody>"       <body><template><tr><td></td></tr></template
"<template><colgroup><tbody>"     <body><template><colgroup></colgroup><tbody></tbody></template
"<template><td><caption>"         <body><template><td></td></template
"<template><tr><caption>"         <body><template><tr></tr></template
"<template><td>a<\/td>b<td>"      <body><template><td>a</td>b<td></td></template
