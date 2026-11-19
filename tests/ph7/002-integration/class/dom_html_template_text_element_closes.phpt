--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a <title>, <style> or <script> inside a template closes at its end tag
--DESCRIPTION--
The end tag that stops an RCDATA or RAWTEXT element's text closes that
element whatever the insertion mode -- the spec's `text` mode. A template's
content mode drops other end tags, and it must not drop this one: the rest
of the template is the element's sibling, not its content.
--FILE--
<?php
foreach (["<head><template><title>t</title><meta></template>", "<template><title>t</title>x</template>", "<template><style>s</style><b>y</b></template>", "<template><script>1</script><p>z</template>", "<body><template><title>t</title>x</template>"] as $c) {
  $d = Dom\HTMLDocument::createFromString("<!doctype html>$c", LIBXML_NOERROR);
  echo str_pad(json_encode($c), 52), substr($d->saveHtml(), 15), "\n";
}

--EXPECT--
"<head><template><title>t<\/title><meta><\/template>"<html><head><template><title>t</title><meta></template></head><body></body></html>
"<template><title>t<\/title>x<\/template>"          <html><head><template><title>t</title>x</template></head><body></body></html>
"<template><style>s<\/style><b>y<\/b><\/template>"  <html><head><template><style>s</style><b>y</b></template></head><body></body></html>
"<template><script>1<\/script><p>z<\/template>"     <html><head><template><script>1</script><p>z</p></template></head><body></body></html>
"<body><template><title>t<\/title>x<\/template>"    <html><head></head><body><template><title>t</title>x</template></body></html>
