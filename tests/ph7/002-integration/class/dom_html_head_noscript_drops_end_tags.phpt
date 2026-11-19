--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a head <noscript> drops stray end tags and reports what it refuses
--DESCRIPTION--
In the in-head-noscript mode every end tag but </noscript> and </br> is a
parse error and is ignored, so what follows stays inside the noscript. A
<head> or nested <noscript> start tag is dropped the same way, and any
other tag (or </br>) is an error that closes the noscript and is re-run in
the head. Each raises unexpected-token at the tag's name.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (str_contains($str, 'tree error')) $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str); return true; });
foreach (["<head><noscript></p><meta>", "<head><noscript></div><meta>", "<head><noscript></br><meta>", "<head><noscript></head><meta>", "<head><noscript></body><meta>", "<head><noscript></html><meta>", "<head><noscript><head><meta>", "<head><noscript><noscript><meta>", "<head><noscript><p>", "<head><noscript><title>t</title>", "<head><noscript><style></style></noscript>", "<head><noscript><meta></meta><link>", "<head><noscript></style><meta>", "<head><noscript></template><meta>"] as $c) {
  $errs = [];
  $h = Dom\HTMLDocument::createFromString("<!doctype html>$c")->saveHtml();
  echo str_pad(json_encode($c), 46), implode(' | ', $errs), "\n    ", substr($h, 15), "\n";
}

--EXPECT--
"<head><noscript><\/p><meta>"                 unexpected-token 34
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><\/div><meta>"               unexpected-token 34-36
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><\/br><meta>"                unexpected-token 34-35
    <html><head><noscript></noscript></head><body><br><meta></body></html>
"<head><noscript><\/head><meta>"              unexpected-token 34-37
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><\/body><meta>"              unexpected-token 34-37
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><\/html><meta>"              unexpected-token 34-37
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><head><meta>"                unexpected-token 33-36
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><noscript><meta>"            unexpected-token 33-40
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><p>"                         unexpected-token 33
    <html><head><noscript></noscript></head><body><p></p></body></html>
"<head><noscript><title>t<\/title>"           unexpected-token 33-37
    <html><head><noscript></noscript><title>t</title></head><body></body></html>
"<head><noscript><style><\/style><\/noscript>"
    <html><head><noscript><style></style></noscript></head><body></body></html>
"<head><noscript><meta><\/meta><link>"        unexpected-token 40-43
    <html><head><noscript><meta><link></noscript></head><body></body></html>
"<head><noscript><\/style><meta>"             unexpected-token 34-38
    <html><head><noscript><meta></noscript></head><body></body></html>
"<head><noscript><\/template><meta>"          unexpected-token 34-41
    <html><head><noscript><meta></noscript></head><body></body></html>
