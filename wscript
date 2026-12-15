#! /usr/bin/env python
# encoding: utf-8

import glob
import os
import shutil

from waflib import Context, Logs, Scripting
from waflib.Tools import waf_unit_test

VERSION = '0.1'
APPNAME = 'harbour-autowifi'
top = '.'
out = 'build'
default_prefix = '/usr'

def rpm_topdir(ctx):
	return os.path.join(Context.out_dir or ctx.path.make_node(out).abspath(), 'rpm')

class RpmContext(Scripting.Dist):
	'''builds the RPM package from the source tree'''
	cmd = 'rpm'

	def execute(self):
		topdir = self.root.make_node(rpm_topdir(self))
		sources = topdir.make_node('SOURCES')
		sources.mkdir()

		self.arch_name = sources.make_node('%s-%s.tar.gz' % (APPNAME, VERSION)).path_from(self.path)
		Scripting.Dist.execute(self)

		# install-rpm takes every package it finds there
		shutil.rmtree(topdir.make_node('RPMS').abspath(), ignore_errors = True)

		spec = self.path.find_node('rpm/%s.spec' % APPNAME)

		if self.exec_command(['rpmbuild', '-bb', '--define', '_topdir ' + topdir.abspath(), spec.abspath()], stdout = None, stderr = None):
			self.fatal('rpmbuild failed')

		for rpm in topdir.ant_glob('RPMS/**/*.rpm'):
			Logs.info('New package created: %s', rpm.path_from(self.path))

class InstallRpmContext(Context.Context):
	'''installs the package built by the rpm command'''
	cmd = 'install-rpm'

	def execute(self):
		rpms = glob.glob(os.path.join(rpm_topdir(self), 'RPMS', '*', '*.rpm'))

		if not rpms:
			self.fatal('No package found, run "waf rpm" first')

		# the way Sailfish SDK does it, with the user's rights
		if self.exec_command(['pkcon', '--plain', '--noninteractive', 'install-local'] + rpms, stdout = None, stderr = None):
			self.fatal('pkcon failed')

def options(opt):
	opt.load('compiler_cxx waf_unit_test')

	grp = opt.add_option_group('Common options')

	grp.add_option('--enable-tests', action = 'store_true', dest = 'TESTS', default = False,
		help = 'build and run unit tests [default: %(default)s]')

def dist(ctx):
	# what the spec file expects from Source0: no top-level directory inside
	ctx.algo = 'tar.gz'
	ctx.tar_prefix = '.'
	ctx.base_path = ctx.path
	ctx.excl = ctx.get_excl() + ' ' + out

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

	if not conf.find_program('lrelease', path_list = [conf.env['QTCORE_' + bins]], var = 'LRELEASE', mandatory = False):
		Logs.warn('lrelease not found: translations will not be built')

	conf.define('TRANSLATIONS_DIR', '%s/share/%s/translations' % (conf.env.PREFIX, APPNAME))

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
		for unit in ['policy', 'traffic']:
			bld.program(
				features = 'test',
				source = 'tests/test_%s.cpp src/%s.cpp' % (unit, unit),
				target = 'test_' + unit,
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

	# sailfish-qml and the daemon look for /usr/share/<name>/translations/<name>-<language>.qm
	if bld.env.LRELEASE:
		for ts in bld.path.ant_glob('translations/*.ts'):
			bld(rule = '${LRELEASE} -silent ${SRC} -qm ${TGT}', source = ts, target = ts.change_ext('.qm'), install_path = '${PREFIX}/share/%s/translations' % name)

	bld.install_files('${PREFIX}/share/applications', name + '.desktop')

	for size in ['86x86', '108x108', '128x128', '172x172']:
		bld.install_as('${PREFIX}/share/icons/hicolor/%s/apps/%s.png' % (size, name), 'icons/%s/%s.png' % (size, name))
