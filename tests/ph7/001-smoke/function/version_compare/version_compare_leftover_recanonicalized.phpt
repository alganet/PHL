--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
version_compare() canonicalizes the leftover of the longer version again, as php's recursive comparison does
--FILE--
<?php
/* When one version runs out of components, php compares what is left of the
 * other against a plain number with a whole new version_compare() -- which
 * canonicalizes that leftover again (unless it starts with '#'). So the "."
 * a "#.." version leaves becomes "", and "1" equals "#..". */
foreach ([['1', '#..'], ['#..', '1'], ['1', '#..-'], ['9999999999999999999', '#..-'], ['1', '#.-'], ['1', '#.'], ['1', '#-'], ['1', '#.1'], ['1.0', '#..'], ['#N#', '.'], ['#N#', '.-'], ['1', '#..x'], ['#.x.', '1']] as [$vcpA, $vcpB]) {
    echo json_encode([$vcpA, $vcpB]), ' ', version_compare($vcpA, $vcpB), "\n";
}
?>
--EXPECT--
["1","#.."] 0
["#..","1"] -1
["1","#..-"] 0
["9999999999999999999","#..-"] 0
["1","#.-"] 1
["1","#."] 1
["1","#-"] 0
["1","#.1"] -1
["1.0","#.."] 1
["#N#","."] 0
["#N#",".-"] 0
["1","#..x"] 1
["#.x.","1"] -1
