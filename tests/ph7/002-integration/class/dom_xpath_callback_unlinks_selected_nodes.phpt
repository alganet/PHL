--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An XPath php:function() callback may unlink the nodes it is selecting
--FILE--
<?php
// A php:function() callback may unlink the very nodes the expression is
// selecting: they stay alive for the evaluation and in the result.
$doc = new DOMDocument;
$doc->loadXML('<list><i>1</i><i>2</i><i>3</i></list>');
$xpath = new DOMXPath($doc);
$xpath->registerNamespace('php', 'http://php.net/xpath');
$xpath->registerPhpFunctions();
function take(array $nodes): bool {
    foreach ($nodes as $node) {
        $node->parentNode?->removeChild($node);
    }
    return true;
}
$found = $xpath->query('//i[php:function("take", .)]');
var_dump($found->length);
foreach ($found as $node) {
    var_dump($node->nodeName, $node->textContent, $node->parentNode);
}
echo $doc->saveXML($doc->documentElement), "\n";
unset($found);
echo "done\n";
--EXPECT--
int(3)
string(1) "i"
string(1) "1"
NULL
string(1) "i"
string(1) "2"
NULL
string(1) "i"
string(1) "3"
NULL
<list/>
done
