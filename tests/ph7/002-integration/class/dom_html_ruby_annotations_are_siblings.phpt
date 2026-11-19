--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: ruby annotations close one another instead of nesting
--DESCRIPTION--
With a <ruby> in scope, an <rb> or <rtc> start tag generates the implied end
tags, closing an open <rb>, <rt>, <rp> or <rtc>; an <rt> or <rp> does the
same but leaves an <rtc> open to go inside. So `<ruby>a<rt>b<rt>c` holds two
sibling <rt>s. lexbor then reports missing-element-in-open-elements-stack:
for <rb>/<rtc> when the current node is not the ruby, for <rt>/<rp> always.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<ruby><rb>a<rt>b<rp>c<rtc>d<rt>e<rb>f</ruby>", "<ruby>a<rt>b<rt>c</ruby>", "<ruby><rtc><rt>x<rtc>y</ruby>",
          "<ruby><rp>(<rt>x<rp>)</ruby>", "<ruby><rb><span>z<rt>w</ruby>", "<rb>a<rt>b", "<ruby><rb>", "<ruby><rtc>",
          "<ruby><rtc><rb>", "<ruby><span><rb>", "<rt>", "<rb>", "<ruby><rt>"];
foreach ($cases as $c) {
    $errs = [];
    $html = Dom\HTMLDocument::createFromString("<!doctype html><body>$c")->saveHtml();
    echo json_encode($c), ": ", implode(' | ', $errs), "\n  ", substr($html, 15), "\n";
}

--EXPECT--
"<ruby><rb>a<rt>b<rp>c<rtc>d<rt>e<rb>f<\/ruby>": missing-element-in-open-elements-stack 34-35 | missing-element-in-open-elements-stack 39-40 | missing-element-in-open-elements-stack 50-51
  <html><head></head><body><ruby><rb>a</rb><rt>b</rt><rp>c</rp><rtc>d<rt>e</rt></rtc><rb>f</rb></ruby></body></html>
"<ruby>a<rt>b<rt>c<\/ruby>": missing-element-in-open-elements-stack 30-31 | missing-element-in-open-elements-stack 35-36
  <html><head></head><body><ruby>a<rt>b</rt><rt>c</rt></ruby></body></html>
"<ruby><rtc><rt>x<rtc>y<\/ruby>": missing-element-in-open-elements-stack 34-35
  <html><head></head><body><ruby><rtc><rt>x</rt></rtc><rtc>y</rtc></ruby></body></html>
"<ruby><rp>(<rt>x<rp>)<\/ruby>": missing-element-in-open-elements-stack 29-30 | missing-element-in-open-elements-stack 34-35 | missing-element-in-open-elements-stack 39-40
  <html><head></head><body><ruby><rp>(</rp><rt>x</rt><rp>)</rp></ruby></body></html>
"<ruby><rb><span>z<rt>w<\/ruby>": missing-element-in-open-elements-stack 40-41 | unexpected-element-in-open-elements-stack 46-49
  <html><head></head><body><ruby><rb><span>z<rt>w</rt></span></rb></ruby></body></html>
"<rb>a<rt>b": missing-element-in-open-elements-stack 23-24 | missing-element-in-open-elements-stack 28-29
  <html><head></head><body><rb>a<rt>b</rt></rb></body></html>
"<ruby><rb>": 
  <html><head></head><body><ruby><rb></rb></ruby></body></html>
"<ruby><rtc>": 
  <html><head></head><body><ruby><rtc></rtc></ruby></body></html>
"<ruby><rtc><rb>": 
  <html><head></head><body><ruby><rtc></rtc><rb></rb></ruby></body></html>
"<ruby><span><rb>": missing-element-in-open-elements-stack 35-36
  <html><head></head><body><ruby><span><rb></rb></span></ruby></body></html>
"<rt>": missing-element-in-open-elements-stack 23-24
  <html><head></head><body><rt></rt></body></html>
"<rb>": missing-element-in-open-elements-stack 23-24
  <html><head></head><body><rb></rb></body></html>
"<ruby><rt>": missing-element-in-open-elements-stack 29-30
  <html><head></head><body><ruby><rt></rt></ruby></body></html>
