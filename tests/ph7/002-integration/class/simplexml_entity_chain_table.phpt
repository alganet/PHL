--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML's property table follows an entity reference chain once
--EXTENSIONS--
simplexml
--INI--
memory_limit=64M
--FILE--
<?php
// entities that refer to each other: the table follows one reference chain
$xml = <<<XML
<?xml version="1.0"?>
<!DOCTYPE doc [
  <!ENTITY inner "core">
  <!ENTITY middle "&inner;">
  <!ENTITY outer "&middle;">
  <!ENTITY other "unused">
]>
<doc><item>&outer;</item><plain>text</plain></doc>
XML;
$sxe = simplexml_load_string($xml);
var_dump($sxe);
print_r($sxe);
echo "\n";
var_dump(array_keys((array) $sxe->item));
echo json_encode($sxe), "\n";
?>
--EXPECT--
object(SimpleXMLElement)#1 (2) {
  ["item"]=>
  object(SimpleXMLElement)#2 (1) {
    ["outer"]=>
    object(SimpleXMLElement)#3 (1) {
      ["outer"]=>
      object(SimpleXMLElement)#4 (1) {
        ["middle"]=>
        object(SimpleXMLElement)#5 (1) {
          ["middle"]=>
          object(SimpleXMLElement)#6 (1) {
            ["inner"]=>
            object(SimpleXMLElement)#7 (1) {
              ["inner"]=>
              string(4) "core"
            }
          }
        }
      }
    }
  }
  ["plain"]=>
  string(4) "text"
}
SimpleXMLElement Object
(
    [item] => SimpleXMLElement Object
        (
            [outer] => SimpleXMLElement Object
                (
                    [outer] => SimpleXMLElement Object
                        (
                            [middle] => SimpleXMLElement Object
                                (
                                    [middle] => SimpleXMLElement Object
                                        (
                                            [inner] => SimpleXMLElement Object
                                                (
                                                    [inner] => core
                                                )

                                        )

                                )

                        )

                )

        )

    [plain] => text
)

array(1) {
  [0]=>
  string(5) "outer"
}
{"item":{"outer":{"outer":{"middle":{"middle":{"inner":{"inner":"core"}}}}}},"plain":"text"}
