--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: the doctype is the document's first child, before earlier comments
--DESCRIPTION--
php's HTML document files its doctype in front of every other child: a
comment written before `<!doctype html>` follows the doctype in childNodes
and in the serialization, as libxml places an HTML document's DTD.
--FILE--
<?php
foreach (["<!--a--><!doctype html>", "<!--a--><!doctype html><!--b-->", "<!--a--> <!doctype html><p>",
          "<!doctype html><!--b-->", "<!--a--><!--b--><!doctype html><html><!--c-->", "<?pi?><!doctype html>x"] as $c) {
    $d = Dom\HTMLDocument::createFromString($c, LIBXML_NOERROR);
    $k = [];
    foreach ($d->childNodes as $n) {
        $k[] = $n->nodeType === 10 ? 'DT' : ($n->nodeType === 8 ? 'C:' . $n->data : $n->nodeName);
    }
    echo json_encode($c), "\n  ", implode(',', $k), "\n  ", $d->saveHtml(), "\n";
}

--EXPECT--
"<!--a--><!doctype html>"
  DT,C:a,HTML
  <!DOCTYPE html><!--a--><html><head></head><body></body></html>
"<!--a--><!doctype html><!--b-->"
  DT,C:a,C:b,HTML
  <!DOCTYPE html><!--a--><!--b--><html><head></head><body></body></html>
"<!--a--> <!doctype html><p>"
  DT,C:a,HTML
  <!DOCTYPE html><!--a--><html><head></head><body><p></p></body></html>
"<!doctype html><!--b-->"
  DT,C:b,HTML
  <!DOCTYPE html><!--b--><html><head></head><body></body></html>
"<!--a--><!--b--><!doctype html><html><!--c-->"
  DT,C:a,C:b,HTML
  <!DOCTYPE html><!--a--><!--b--><html><!--c--><head></head><body></body></html>
"<?pi?><!doctype html>x"
  DT,C:?pi?,HTML
  <!DOCTYPE html><!--?pi?--><html><head></head><body>x</body></html>
