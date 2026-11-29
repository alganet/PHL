--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modern attribute takes value and nodeValue literally; the 2004 one parses entity references
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
// libxml 2.9 warns about the bare '&' a legacy value/nodeValue write parses;
// 2.13+ takes it silently. php passes on its build's answer, so that one
// warning is set aside; every value and serialization is still pinned.
set_error_handler(fn($no, $str) => str_contains($str, 'unterminated entity reference'));
foreach (['modern' => Dom\XMLDocument::createFromString('<r a="x"/>'), 'legacy' => (function() { $d = new DOMDocument; $d->loadXML('<r a="x"/>'); return $d; })()] as $fam => $d) {
  $attr = $d->documentElement->getAttributeNode('a');
  foreach (['value', 'nodeValue', 'textContent'] as $p) {
    foreach (['&', '&amp;', '&lt;b&gt;', 'a&#65;b', '&undefined;'] as $v) {
      try { $attr->$p = $v; echo "$fam $p ", var_export($v, true), " -> ", var_export($attr->value, true), " ", $d->saveXML($d->documentElement), "\n"; } catch (Throwable $e) { echo "$fam $p ", get_class($e), ": ", $e->getMessage(), "\n"; }
    }
  }
}
--EXPECT--
modern value '&' -> '&' <r a="&amp;"/>
modern value '&amp;' -> '&amp;' <r a="&amp;amp;"/>
modern value '&lt;b&gt;' -> '&lt;b&gt;' <r a="&amp;lt;b&amp;gt;"/>
modern value 'a&#65;b' -> 'a&#65;b' <r a="a&amp;#65;b"/>
modern value '&undefined;' -> '&undefined;' <r a="&amp;undefined;"/>
modern nodeValue '&' -> '&' <r a="&amp;"/>
modern nodeValue '&amp;' -> '&amp;' <r a="&amp;amp;"/>
modern nodeValue '&lt;b&gt;' -> '&lt;b&gt;' <r a="&amp;lt;b&amp;gt;"/>
modern nodeValue 'a&#65;b' -> 'a&#65;b' <r a="a&amp;#65;b"/>
modern nodeValue '&undefined;' -> '&undefined;' <r a="&amp;undefined;"/>
modern textContent '&' -> '&' <r a="&amp;"/>
modern textContent '&amp;' -> '&amp;' <r a="&amp;amp;"/>
modern textContent '&lt;b&gt;' -> '&lt;b&gt;' <r a="&amp;lt;b&amp;gt;"/>
modern textContent 'a&#65;b' -> 'a&#65;b' <r a="a&amp;#65;b"/>
modern textContent '&undefined;' -> '&undefined;' <r a="&amp;undefined;"/>
legacy value '&' -> '' <r a=""/>
legacy value '&amp;' -> '&' <r a="&amp;"/>
legacy value '&lt;b&gt;' -> '<b>' <r a="&lt;b&gt;"/>
legacy value 'a&#65;b' -> 'aAb' <r a="aAb"/>
legacy value '&undefined;' -> '' <r a="&undefined;"/>
legacy nodeValue '&' -> '' <r a=""/>
legacy nodeValue '&amp;' -> '&' <r a="&amp;"/>
legacy nodeValue '&lt;b&gt;' -> '<b>' <r a="&lt;b&gt;"/>
legacy nodeValue 'a&#65;b' -> 'aAb' <r a="aAb"/>
legacy nodeValue '&undefined;' -> '' <r a="&undefined;"/>
legacy textContent '&' -> '&' <r a="&amp;"/>
legacy textContent '&amp;' -> '&amp;' <r a="&amp;amp;"/>
legacy textContent '&lt;b&gt;' -> '&lt;b&gt;' <r a="&amp;lt;b&amp;gt;"/>
legacy textContent 'a&#65;b' -> 'a&#65;b' <r a="a&amp;#65;b"/>
legacy textContent '&undefined;' -> '&undefined;' <r a="&amp;undefined;"/>
