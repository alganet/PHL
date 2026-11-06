--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A SimpleXML object is truthy by php's emptiness question, not by its table
--EXTENSIONS--
simplexml
--FILE--
<?php
$shapes = [
    '<r><a> </a></r>', '<r><a></a></r>', '<r><a>x</a></r>', '<r><a k="1"/></r>',
    '<r><a><!--c--></a></r>', '<r><a><b/></a><z/></r>', '<r><a>  </a><a>y</a></r>',
    '<r xmlns:p="u"><a><p:b/></a></r>', "<r>\n<a>\n</a>\n</r>",
];
foreach ($shapes as $xml) {
    $r = simplexml_load_string($xml);
    $one = $r->a[0];
    printf("%-36s one=%s set=%s kids=%s attrs=%s empty=%s\n", json_encode($xml),
        var_export((bool) $one, true), var_export((bool) $r->a, true),
        var_export((bool) $one->children(), true), var_export((bool) $one->attributes(), true),
        var_export(empty($one), true));
}
?>
--EXPECT--
"<r><a> <\/a><\/r>"                  one=true set=true kids=false attrs=false empty=false
"<r><a><\/a><\/r>"                   one=false set=true kids=false attrs=false empty=true
"<r><a>x<\/a><\/r>"                  one=true set=true kids=false attrs=false empty=false
"<r><a k=\"1\"\/><\/r>"              one=true set=true kids=true attrs=true empty=false
"<r><a><!--c--><\/a><\/r>"           one=true set=true kids=false attrs=false empty=false
"<r><a><b\/><\/a><z\/><\/r>"         one=true set=true kids=true attrs=false empty=false
"<r><a>  <\/a><a>y<\/a><\/r>"        one=true set=true kids=false attrs=false empty=false
"<r xmlns:p=\"u\"><a><p:b\/><\/a><\/r>" one=false set=true kids=false attrs=false empty=true
"<r>\n<a>\n<\/a>\n<\/r>"             one=true set=true kids=false attrs=false empty=false
