--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a <table> after content fostered out of a table closes the open one
--DESCRIPTION--
What a table fosters out -- a <marquee>, an <object>, an <applet>, a <div> --
leaves the parser in the table's own mode, whose table scope only a table, a
template or the root bounds. A second <table> there closes the open table
and opens beside it; inside a cell or a caption it nests, as the body's
rules allow. A <form> after fostered content is the table mode's too.
--FILE--
<?php
foreach (["<table><marquee><button><table>", "<table><marquee><table>", "<table><object><table>", "<table><div><table>", "<table><b><marquee></i></i><table>", "<table><td><marquee><table>", "<table><caption><object><table>", "<table><td><div><table>", "<object><table><td><table>", "<table><select><table>", "<table><template><marquee><table>", "<table><applet><span><table>", "<table><marquee><form>x", "<table><object><form><input>", "<table><td><marquee><form>y"] as $c) {
  echo str_pad(json_encode($c), 46), substr(Dom\HTMLDocument::createFromString("<!doctype html><body>$c", LIBXML_NOERROR)->saveHtml(), 34, -14), "\n";
}

--EXPECT--
"<table><marquee><button><table>"             <body><marquee><button></button></marquee><table></table><table></table>
"<table><marquee><table>"                     <body><marquee></marquee><table></table><table></table>
"<table><object><table>"                      <body><object></object><table></table><table></table>
"<table><div><table>"                         <body><div></div><table></table><table></table>
"<table><b><marquee><\/i><\/i><table>"        <body><b><marquee></marquee></b><table></table><table></table>
"<table><td><marquee><table>"                 <body><table><tbody><tr><td><marquee><table></table></marquee></td></tr></tbody></table>
"<table><caption><object><table>"             <body><table><caption><object><table></table></object></caption></table>
"<table><td><div><table>"                     <body><table><tbody><tr><td><div><table></table></div></td></tr></tbody></table>
"<object><table><td><table>"                  <body><object><table><tbody><tr><td><table></table></td></tr></tbody></table></object>
"<table><select><table>"                      <body><select></select><table></table><table></table>
"<table><template><marquee><table>"           <body><table><template><marquee><table></table></marquee></template></table>
"<table><applet><span><table>"                <body><applet><span></span></applet><table></table><table></table>
"<table><marquee><form>x"                     <body><marquee><form></form>x</marquee><table></table>
"<table><object><form><input>"                <body><object><form></form><input></object><table></table>
"<table><td><marquee><form>y"                 <body><table><tbody><tr><td><marquee><form>y</form></marquee></td></tr></tbody></table>
