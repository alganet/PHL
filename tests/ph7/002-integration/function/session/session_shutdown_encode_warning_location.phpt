--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The session encoder's warnings raised by php's own shutdown write have no frame to name: "PHP Request Shutdown: ... in Unknown on line 0"
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = __DIR__ . '/session_shutdown_encode_warning_location.d';
@mkdir($dir);
session_save_path($dir);
session_start();
$_SESSION[7] = 'numeric';
$_SESSION['foo|bar'] = 'value';
echo "end\n";
?>
--CLEAN--
<?php
$dir = __DIR__ . '/session_shutdown_encode_warning_location.d';
array_map('unlink', glob("$dir/sess_*"));
@rmdir($dir);
?>
--EXPECT--
end

Warning: PHP Request Shutdown: Skipping numeric key 7 in Unknown on line 0

Warning: PHP Request Shutdown: Failed to write session data. Data contains invalid key "foo|bar" in Unknown on line 0
