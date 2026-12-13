#! /usr/bin/env python
# encoding: utf-8

from waflib import Logs
from waflib.Tools import waf_unit_test

VERSION = '0.1'
APPNAME = 'harbour-autowifi'
top = '.'
default_prefix = '/usr'

def options(opt):
	opt.load('compiler_cxx waf_unit_test')

	grp = opt.add_option_group('Common options')

	grp.add_option('--enable-tests', action = 'store_true', dest = 'TESTS', default = False,
		help = 'build and run unit tests [default: %(default)s]')

def configure(conf):
	conf.load('compiler_cxx waf_unit_test')

	conf.env.TESTS = conf.options.TESTS

	if not conf.env.CXXFLAGS:
		conf.env.CXXFLAGS = ['-O2']

	# Qt is built with -reduce-relocations, its headers refuse to compile without -fPIC
	conf.env.append_unique('CXXFLAGS', ['-fPIC', '-Wall', '-Wextra'])

	# Sailfish OS has Qt 5.6, Qt 6 is only here for building and testing on a desktop
	for qt, bins in [('Qt5', 'host_bins'), ('Qt6', 'libexecdir')]:
		if conf.check_cfg(package = qt + 'Core', uselib_store = 'QTCORE', variables = [bins], mandatory = False):
			break
	else:
		conf.fatal('Qt development files not found')

	# waf's qt5 tool can't parse Qt 5.6 configuration files, and only moc is needed here
	conf.find_program('moc', path_list = [conf.env['QTCORE_' + bins]], var = 'MOC')
	conf.check_cfg(package = '%sCore %sDBus' % (qt, qt), uselib_store = 'QT', args = '--cflags --libs')

	keepalive = conf.check_cfg(package = 'keepalive', uselib_store = 'KEEPALIVE', args = '--cflags --libs', mandatory = False)
	conf.define('HAVE_KEEPALIVE', 1 if keepalive else 0)

	if not keepalive:
		Logs.warn('libkeepalive not found: the daemon will not wake the device up, so a suspended device keeps the hotspot on')

def build(bld):
	name = APPNAME
	source = bld.path.ant_glob('src/*.cpp')

	for header in ['connman.h', 'daemon.h', 'waketimer.h']:
		target = 'moc_' + header.replace('.h', '.cpp')
		bld(rule = '${MOC} ${SRC} -o ${TGT}', source = 'src/' + header, target = target)
		source += [target]

	bld.program(
		source = source,
		target = name + 'd',
		includes = 'src',
		use = 'QT KEEPALIVE',
		install_path = bld.env.BINDIR
	)

	if bld.env.TESTS:
		bld.program(
			features = 'test',
			source = 'tests/test_policy.cpp src/policy.cpp',
			target = 'test_policy',
			includes = 'src',
			install_path = None
		)

		bld.add_post_fun(waf_unit_test.summary)
		bld.add_post_fun(waf_unit_test.set_exit_code)

	# started with the user session, and through D-Bus if the app needs it earlier
	units = '${PREFIX}/lib/systemd/user'
	bld(features = 'subst', source = name + '.service.in', target = name + '.service', install_path = units)
	bld.symlink_as('%s/user-session.target.wants/%s.service' % (units, name), '../%s.service' % name)
	bld.install_files('${PREFIX}/share/dbus-1/services', 'gay.fwgs.autowifi.service')

	# sailfish-qml looks for /usr/share/<name>/qml/<name>.qml
	qml = bld.path.find_dir('qml')
	bld.install_files('${PREFIX}/share/%s/qml' % name, qml.ant_glob('**/*.qml'), cwd = qml, relative_trick = True)

	bld.install_files('${PREFIX}/share/applications', name + '.desktop')

	for size in ['86x86', '108x108', '128x128', '172x172']:
		bld.install_as('${PREFIX}/share/icons/hicolor/%s/apps/%s.png' % (size, name), 'icons/%s/%s.png' % (size, name))
