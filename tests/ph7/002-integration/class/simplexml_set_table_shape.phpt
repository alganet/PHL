--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML shows a named set as a list only in php's shape, and a lone text child as its value
--EXTENSIONS--
simplexml
--FILE--
<?php
// php lists a named SET (as [0], [1]...) only when the first match has
// exactly one leaf child, siblings after it, and shares its parent
$shapes = [
    "<r>\n  <first><foo/></first>\n</r>",
    '<r><a><b/></a><a/></r>',
    '<r><a><!--note--></a><z/></r>',
    '<r><a><![CDATA[data]]></a><z/></r>',
    '<r><a>  </a><a>y</a></r>',
    '<r><a>x</a></r>',
    '<r><a>x<b/></a><z/></r>',
];
foreach ($shapes as $xml) {
    $sxe = simplexml_load_string($xml);
    $set = $sxe->children()[0]->getName();
    echo json_encode($xml), "\n";
    print_r($sxe->$set);
    echo json_encode($sxe->$set), "\n\n";
}
?>
--EXPECT--
"<r>\n  <first><foo\/><\/first>\n<\/r>"
SimpleXMLElement Object
(
    [0] => SimpleXMLElement Object
        (
            [foo] => SimpleXMLElement Object
                (
                )

        )

)
{"0":{"foo":{}}}

"<r><a><b\/><\/a><a\/><\/r>"
SimpleXMLElement Object
(
    [0] => SimpleXMLElement Object
        (
            [b] => SimpleXMLElement Object
                (
                )

        )

    [1] => SimpleXMLElement Object
        (
        )

)
{"0":{"b":{}},"1":{}}

"<r><a><!--note--><\/a><z\/><\/r>"
SimpleXMLElement Object
(
    [0] => SimpleXMLElement Object
        (
            [comment] => SimpleXMLElement Object
                (
                )

        )

)
{"0":{"comment":{}}}

"<r><a><![CDATA[data]]><\/a><z\/><\/r>"
SimpleXMLElement Object
(
    [0] => SimpleXMLElement Object
        (
        )

)
{"0":{}}

"<r><a>  <\/a><a>y<\/a><\/r>"
SimpleXMLElement Object
(
    [0] => SimpleXMLElement Object
        (
        )

    [1] => y
)
{"0":{},"1":"y"}

"<r><a>x<\/a><\/r>"
SimpleXMLElement Object
(
    [0] => x
)
{"0":"x"}

"<r><a>x<b\/><\/a><z\/><\/r>"
SimpleXMLElement Object
(
    [b] => SimpleXMLElement Object
        (
        )

)
{"b":{}}

