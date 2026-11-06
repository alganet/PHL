--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Node::insertBefore() checks the reference node before the ancestor and kind rules
--EXTENSIONS--
dom
--FILE--
<?php
foreach (['modern', 'legacy'] as $tree) {
    if ($tree === 'modern') {
        $doc = Dom\XMLDocument::createFromString('<garden><bed/><path/></garden>');
        $away = Dom\XMLDocument::createFromString('<field/>');
    } else {
        $doc = new DOMDocument();
        $doc->loadXML('<garden><bed/><path/></garden>');
        $away = new DOMDocument();
        $away->loadXML('<field/>');
    }
    $garden = $doc->documentElement;
    $bed = $garden->firstChild;
    $path = $garden->lastChild;
    $cases = [
        'ancestor before a non-child' => fn() => $bed->insertBefore($garden, $garden),
        'ancestor appended' => fn() => $bed->insertBefore($garden, null),
        'document before a non-child' => fn() => $bed->insertBefore($doc, $path),
        'document before a child' => fn() => $garden->insertBefore($doc, $bed),
        'foreign node before a non-child' => fn() => $garden->insertBefore($away->documentElement, $garden),
        'text into the document before a non-child' => fn() => $doc->insertBefore($doc->createTextNode('x'), $bed),
    ];
    foreach ($cases as $label => $call) {
        try {
            $call();
            echo "$tree, $label: inserted\n";
        } catch (DOMException $e) {
            echo "$tree, $label: ", $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECT--
modern, ancestor before a non-child: Not Found Error
modern, ancestor appended: Hierarchy Request Error
modern, document before a non-child: Not Found Error
modern, document before a child: Hierarchy Request Error
modern, foreign node before a non-child: Wrong Document Error
modern, text into the document before a non-child: Not Found Error
legacy, ancestor before a non-child: Hierarchy Request Error
legacy, ancestor appended: Hierarchy Request Error
legacy, document before a non-child: Hierarchy Request Error
legacy, document before a child: Hierarchy Request Error
legacy, foreign node before a non-child: Wrong Document Error
legacy, text into the document before a non-child: Not Found Error
