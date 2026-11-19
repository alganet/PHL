--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports a start tag that closes more than the element it ends
--DESCRIPTION--
A start tag that closes an open <p>, a <li> closing the previous list item,
a <dd> or <dt> closing the previous one, and a heading opened while another
is the current node: each is unexpected-element-in-open-elements-stack when
the element it ends would not be the current node once the implied end tags
are generated -- something else (a <span>, a <u>) is still open inside it.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<p><u><p>", "<p><u><div>", "<p><p>", "<p><span><h1>", "<p><span><hr>", "<p><span><table>",
          "<p><span><pre>", "<p><span><form>", "<p><span><xmp>", "<p><span><plaintext>", "<p><span><li>",
          "<li><span><li>", "<li><li>", "<li><div><li>", "<li><p><li>", "<li><ul><li><span><li>",
          "<dd><span><dd>", "<dd><span><dt>", "<dt><dd>", "<h1><h2>", "<h1><span><h2>", "<h1></h1><h2>"];
foreach ($cases as $c) {
    $errs = [];
    Dom\HTMLDocument::createFromString("<!doctype html><body>$c");
    echo str_pad(json_encode($c), 30), implode(' | ', $errs), "\n";
}

--EXPECT--
"<p><u><p>"                   unexpected-element-in-open-elements-stack 29
"<p><u><div>"                 unexpected-element-in-open-elements-stack 29-31
"<p><p>"                      
"<p><span><h1>"               unexpected-element-in-open-elements-stack 32-33
"<p><span><hr>"               unexpected-element-in-open-elements-stack 32-33
"<p><span><table>"            unexpected-element-in-open-elements-stack 32-36
"<p><span><pre>"              unexpected-element-in-open-elements-stack 32-34
"<p><span><form>"             unexpected-element-in-open-elements-stack 32-35
"<p><span><xmp>"              unexpected-element-in-open-elements-stack 32-34
"<p><span><plaintext>"        unexpected-element-in-open-elements-stack 32-40
"<p><span><li>"               unexpected-element-in-open-elements-stack 32-33
"<li><span><li>"              unexpected-element-in-open-elements-stack 33-34
"<li><li>"                    
"<li><div><li>"               unexpected-element-in-open-elements-stack 32-33
"<li><p><li>"                 
"<li><ul><li><span><li>"      unexpected-element-in-open-elements-stack 41-42
"<dd><span><dd>"              unexpected-element-in-open-elements-stack 33-34
"<dd><span><dt>"              unexpected-element-in-open-elements-stack 33-34
"<dt><dd>"                    
"<h1><h2>"                    unexpected-element-in-open-elements-stack 27-28
"<h1><span><h2>"              
"<h1><\/h1><h2>"              
