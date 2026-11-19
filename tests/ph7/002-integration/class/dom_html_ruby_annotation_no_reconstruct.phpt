--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: ruby annotations do not reopen closed formatting elements
--DESCRIPTION--
An <rb>, <rt>, <rp> or <rtc> start tag is inserted where the stack stands:
unlike other ordinary start tags its rule has no step that reconstructs the
active formatting elements, so a <b> a block closed stays outside the
annotation -- the annotation's own text reopens it inside.
--FILE--
<?php
foreach (["<p><b><div><rt>x", "<p><b><div><rp>x", "<p><b><div><rb>x", "<p><b><div><rtc>x", "<p><span><b><div><rt>", "<p><b><div><ruby><rt>y", "<p><b><div><span>x", "x<span><rp><b></span><rt>"] as $c) {
  echo str_pad(json_encode($c), 30), substr(Dom\HTMLDocument::createFromString("<!doctype html><body>$c", LIBXML_NOERROR)->saveHtml(), 34, -14), "\n";
}

--EXPECT--
"<p><b><div><rt>x"            <body><p><b></b></p><div><rt><b>x</b></rt></div>
"<p><b><div><rp>x"            <body><p><b></b></p><div><rp><b>x</b></rp></div>
"<p><b><div><rb>x"            <body><p><b></b></p><div><rb><b>x</b></rb></div>
"<p><b><div><rtc>x"           <body><p><b></b></p><div><rtc><b>x</b></rtc></div>
"<p><span><b><div><rt>"       <body><p><span><b></b></span></p><div><rt></rt></div>
"<p><b><div><ruby><rt>y"      <body><p><b></b></p><div><b><ruby><rt>y</rt></ruby></b></div>
"<p><b><div><span>x"          <body><p><b></b></p><div><b><span>x</span></b></div>
"x<span><rp><b><\/span><rt>"  <body>x<span><rp><b></b></rp></span><rt></rt>
