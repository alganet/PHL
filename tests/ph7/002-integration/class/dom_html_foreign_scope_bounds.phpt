--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
MathML and SVG integration points bound the scopes and stop the walks lexbor's do
--FILE--
<?php
foreach (["<svg><foreignObject></body>x", "<math><mi></body>x", "<math><mi></p>x", "<p><svg><desc></p>x", "<p><math><mtext><p>x", "<ul><li><svg><title><li>x", "<h1><math><annotation-xml></h1>x", "<div><svg><foreignObject></div>x", "<button><math><mo><button>x", "<table><td></col>x", "<table><td></caption>x", "<table><td></html>x", "<table><td></colgroup>x", "<dl><dt><svg><desc><dd>x", "<p><svg><g></p>x", "<math><annotation-xml encoding=text/html><p></p></math>x", "<div><math><annotation-xml></div>x", "<div><math><annotation-xml encoding=text/html></div>x", "<div><math><annotation-xml encoding=foo></div>x", "<h1><math><annotation-xml encoding=text/html></h1>x", "<div><math><mi></div>x", "<div><svg><title></div>x", "<div><svg><desc></div>x", "<dl><dt><svg><desc><dd>x", "<dl><dt><math><mi><dd>x", "<dl><dt><math><annotation-xml><dd>x", "<ul><li><svg><foreignObject><li>x", "<ul><li><svg><title><li>x", "<p><svg><title></span>x", "<span><svg><title></span>x", "<span><math><annotation-xml></span>x", "<h1><math><mi></h1>x", "<h2><svg><title></h2>x", "<h3><svg><foreignObject></h3>x", "<h1><math><annotation-xml></h2>x", "<ul><li><math><annotation-xml><li>x", "<ul><li><math><mo><li>x", "<p><math><annotation-xml></address>x", "<div><math><annotation-xml></div>x", "<li><math><annotation-xml></li>x", "<dd><svg><desc></dd>x", "<dd><math><annotation-xml></dd>x", "<ol><li><math><annotation-xml></ol>x", "<applet><math><annotation-xml></applet>x", "<b><math><annotation-xml></b>x", "<b><svg><desc></b>x", "<b><object></b>x", "<b><marquee></b>x", "<b><applet></b>x", "<b><table><td></b>x", "<b><table><caption></b>x", "<a><svg><desc></a>x", "<i><math><mi></i>x", "<b><template></b>x"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<svg><foreignObject><\/body>x"
  <!DOCTYPE html><html><head></head><body><svg><foreignObject>x</foreignObject></svg></body></html>
  unexpected-element-in-open-elements-stack 44-47|no-body-element-in-scope 44-47
"<math><mi><\/body>x"
  <!DOCTYPE html><html><head></head><body><math><mi>x</mi></math></body></html>
  unexpected-element-in-open-elements-stack 34-37|no-body-element-in-scope 34-37
"<math><mi><\/p>x"
  <!DOCTYPE html><html><head></head><body><math><mi><p></p>x</mi></math></body></html>
  unexpected-token 34|unexpected-closed-token 34
"<p><svg><desc><\/p>x"
  <!DOCTYPE html><html><head></head><body><p><svg><desc><p></p>x</desc></svg></p></body></html>
  unexpected-token 38|unexpected-closed-token 38
"<p><math><mtext><p>x"
  <!DOCTYPE html><html><head></head><body><p><math><mtext><p>x</p></mtext></math></p></body></html>
  
"<ul><li><svg><title><li>x"
  <!DOCTYPE html><html><head></head><body><ul><li><svg><title><li>x</li></title></svg></li></ul></body></html>
  
"<h1><math><annotation-xml><\/h1>x"
  <!DOCTYPE html><html><head></head><body><h1><math><annotation-xml></annotation-xml></math></h1>x</body></html>
  unexpected-element-in-open-elements-stack 50-51|unexpected-element-in-open-elements-stack 50-51
"<div><svg><foreignObject><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><svg><foreignObject>x</foreignObject></svg></div></body></html>
  unexpected-element-in-open-elements-stack 49-51|unexpected-closed-token 49-51
"<button><math><mo><button>x"
  <!DOCTYPE html><html><head></head><body><button><math><mo><button>x</button></mo></math></button></body></html>
  
"<table><td><\/col>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-37
"<table><td><\/caption>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-41
"<table><td><\/html>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-38
"<table><td><\/colgroup>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-42
"<dl><dt><svg><desc><dd>x"
  <!DOCTYPE html><html><head></head><body><dl><dt><svg><desc><dd>x</dd></desc></svg></dt></dl></body></html>
  
"<p><svg><g><\/p>x"
  <!DOCTYPE html><html><head></head><body><p><svg><g></g></svg></p>x</body></html>
  unexpected-token 35
"<math><annotation-xml encoding=text\/html><p><\/p><\/math>x"
  <!DOCTYPE html><html><head></head><body><math><annotation-xml encoding="text/html"><p></p></annotation-xml></math>x</body></html>
  unexpected-element-in-open-elements-stack 72-75
"<div><math><annotation-xml><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><math><annotation-xml>x</annotation-xml></math></div></body></html>
  unexpected-element-in-open-elements-stack 51-53|unexpected-closed-token 51-53
"<div><math><annotation-xml encoding=text\/html><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><math><annotation-xml encoding="text/html">x</annotation-xml></math></div></body></html>
  unexpected-element-in-open-elements-stack 70-72|unexpected-closed-token 70-72
"<div><math><annotation-xml encoding=foo><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><math><annotation-xml encoding="foo">x</annotation-xml></math></div></body></html>
  unexpected-element-in-open-elements-stack 64-66|unexpected-closed-token 64-66
"<h1><math><annotation-xml encoding=text\/html><\/h1>x"
  <!DOCTYPE html><html><head></head><body><h1><math><annotation-xml encoding="text/html"></annotation-xml></math></h1>x</body></html>
  unexpected-element-in-open-elements-stack 69-70|unexpected-element-in-open-elements-stack 69-70
"<div><math><mi><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><math><mi>x</mi></math></div></body></html>
  unexpected-element-in-open-elements-stack 39-41|unexpected-closed-token 39-41
"<div><svg><title><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><svg><title>x</title></svg></div></body></html>
  unexpected-element-in-open-elements-stack 41-43|unexpected-closed-token 41-43
"<div><svg><desc><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><svg><desc>x</desc></svg></div></body></html>
  unexpected-element-in-open-elements-stack 40-42|unexpected-closed-token 40-42
"<dl><dt><svg><desc><dd>x"
  <!DOCTYPE html><html><head></head><body><dl><dt><svg><desc><dd>x</dd></desc></svg></dt></dl></body></html>
  
"<dl><dt><math><mi><dd>x"
  <!DOCTYPE html><html><head></head><body><dl><dt><math><mi><dd>x</dd></mi></math></dt></dl></body></html>
  
"<dl><dt><math><annotation-xml><dd>x"
  <!DOCTYPE html><html><head></head><body><dl><dt><math><annotation-xml></annotation-xml></math></dt><dd>x</dd></dl></body></html>
  unexpected-token 53-54
"<ul><li><svg><foreignObject><li>x"
  <!DOCTYPE html><html><head></head><body><ul><li><svg><foreignObject><li>x</li></foreignObject></svg></li></ul></body></html>
  
"<ul><li><svg><title><li>x"
  <!DOCTYPE html><html><head></head><body><ul><li><svg><title><li>x</li></title></svg></li></ul></body></html>
  
"<p><svg><title><\/span>x"
  <!DOCTYPE html><html><head></head><body><p><svg><title>x</title></svg></p></body></html>
  unexpected-element-in-open-elements-stack 39-42|unexpected-closed-token 39-42
"<span><svg><title><\/span>x"
  <!DOCTYPE html><html><head></head><body><span><svg><title>x</title></svg></span></body></html>
  unexpected-element-in-open-elements-stack 42-45|unexpected-closed-token 42-45
"<span><math><annotation-xml><\/span>x"
  <!DOCTYPE html><html><head></head><body><span><math><annotation-xml>x</annotation-xml></math></span></body></html>
  unexpected-element-in-open-elements-stack 52-55|unexpected-closed-token 52-55
"<h1><math><mi><\/h1>x"
  <!DOCTYPE html><html><head></head><body><h1><math><mi></mi></math></h1>x</body></html>
  unexpected-element-in-open-elements-stack 38-39|unexpected-element-in-open-elements-stack 38-39
"<h2><svg><title><\/h2>x"
  <!DOCTYPE html><html><head></head><body><h2><svg><title></title></svg></h2>x</body></html>
  unexpected-element-in-open-elements-stack 40-41|unexpected-element-in-open-elements-stack 40-41
"<h3><svg><foreignObject><\/h3>x"
  <!DOCTYPE html><html><head></head><body><h3><svg><foreignObject></foreignObject></svg></h3>x</body></html>
  unexpected-element-in-open-elements-stack 48-49|unexpected-element-in-open-elements-stack 48-49
"<h1><math><annotation-xml><\/h2>x"
  <!DOCTYPE html><html><head></head><body><h1><math><annotation-xml></annotation-xml></math></h1>x</body></html>
  unexpected-element-in-open-elements-stack 50-51|unexpected-element-in-open-elements-stack 50-51
"<ul><li><math><annotation-xml><li>x"
  <!DOCTYPE html><html><head></head><body><ul><li><math><annotation-xml></annotation-xml></math></li><li>x</li></ul></body></html>
  unexpected-token 53-54
"<ul><li><math><mo><li>x"
  <!DOCTYPE html><html><head></head><body><ul><li><math><mo><li>x</li></mo></math></li></ul></body></html>
  
"<p><math><annotation-xml><\/address>x"
  <!DOCTYPE html><html><head></head><body><p><math><annotation-xml>x</annotation-xml></math></p></body></html>
  unexpected-element-in-open-elements-stack 49-55|unexpected-closed-token 49-55
"<div><math><annotation-xml><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><math><annotation-xml>x</annotation-xml></math></div></body></html>
  unexpected-element-in-open-elements-stack 51-53|unexpected-closed-token 51-53
"<li><math><annotation-xml><\/li>x"
  <!DOCTYPE html><html><head></head><body><li><math><annotation-xml>x</annotation-xml></math></li></body></html>
  unexpected-element-in-open-elements-stack 50-51|unexpected-closed-token 50-51
"<dd><svg><desc><\/dd>x"
  <!DOCTYPE html><html><head></head><body><dd><svg><desc>x</desc></svg></dd></body></html>
  unexpected-element-in-open-elements-stack 39-40|unexpected-closed-token 39-40
"<dd><math><annotation-xml><\/dd>x"
  <!DOCTYPE html><html><head></head><body><dd><math><annotation-xml>x</annotation-xml></math></dd></body></html>
  unexpected-element-in-open-elements-stack 50-51|unexpected-closed-token 50-51
"<ol><li><math><annotation-xml><\/ol>x"
  <!DOCTYPE html><html><head></head><body><ol><li><math><annotation-xml>x</annotation-xml></math></li></ol></body></html>
  unexpected-element-in-open-elements-stack 54-55|unexpected-closed-token 54-55
"<applet><math><annotation-xml><\/applet>x"
  <!DOCTYPE html><html><head></head><body><applet><math><annotation-xml>x</annotation-xml></math></applet></body></html>
  unexpected-element-in-open-elements-stack 54-59|unexpected-closed-token 54-59
"<b><math><annotation-xml><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><math><annotation-xml>x</annotation-xml></math></b></body></html>
  unexpected-element-in-open-elements-stack 49|missing-element-in-scope 49
"<b><svg><desc><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><svg><desc>x</desc></svg></b></body></html>
  unexpected-element-in-open-elements-stack 38|missing-element-in-scope 38
"<b><object><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><object>x</object></b></body></html>
  
"<b><marquee><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><marquee>x</marquee></b></body></html>
  
"<b><applet><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><applet>x</applet></b></body></html>
  
"<b><table><td><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><table><tbody><tr><td>x</td></tr></tbody></table></b></body></html>
  unexpected-token 33-34
"<b><table><caption><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><table><caption>x</caption></table></b></body></html>
  
"<a><svg><desc><\/a>x"
  <!DOCTYPE html><html><head></head><body><a><svg><desc>x</desc></svg></a></body></html>
  unexpected-element-in-open-elements-stack 38|missing-element-in-scope 38
"<i><math><mi><\/i>x"
  <!DOCTYPE html><html><head></head><body><i><math><mi>x</mi></math></i></body></html>
  unexpected-element-in-open-elements-stack 37|missing-element-in-scope 37
"<b><template><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><template>x</template></b></body></html>
  unexpected-closed-token 37
