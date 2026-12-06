// ChillFarmGame CI. The steps themselves live in CI/ChillFarmGame.BuildGraph.xml;
// this file only decides when to run them and what Jenkins keeps. Setup: Docs/CI.md.
//
// Every change on the branch: compile editor + game, run the automation specs, validate content.
// Nightly (03:xx) or with PACKAGE ticked: also cook and package a Win64 Development build and run the
// perf test on it; a perf regression marks the build unstable.

pipeline {
	agent any

	options {
		timestamps()
		disableConcurrentBuilds()
		// Jenkins lives on the system drive and a nightly's archived package is ~1 GB, so keep little.
		buildDiscarder(logRotator(numToKeepStr: '10', artifactNumToKeepStr: '3'))
		timeout(time: 4, unit: 'HOURS')
	}

	environment {
		// The perf test's history, kept outside the workspace so a wiped workspace doesn't lose it.
		CFG_PERF_HISTORY = 'C:\\ProgramData\\ChillFarmGameCI\\perf-history.csv'
	}

	parameters {
		booleanParam(name: 'PACKAGE', defaultValue: false, description: 'Also cook and package a Win64 build (the nightly does this anyway)')
		string(name: 'TEST_FILTER', defaultValue: '', description: 'Automation test prefixes, joined with +. Empty: everything but ChillFarmGame.Reports on a push, everything at night')
		string(name: 'UE_ROOT', defaultValue: 'W:\\Binary Unreal Engine\\UE_5.8', description: 'Engine root (the folder that holds Engine\\)')
	}

	triggers {
		// GitHub can't reach a Jenkins on 127.0.0.1, so poll for new commits instead of a webhook.
		pollSCM('H/10 * * * *')
		cron('H 3 * * *')
	}

	stages {
		stage('Pick target') {
			steps {
				script {
					def nightly = !currentBuild.getBuildCauses('hudson.triggers.TimerTrigger$TimerTriggerCause').isEmpty()
					env.CI_TARGET = (params.PACKAGE || nightly) ? 'Nightly' : 'CI'
					currentBuild.description = env.CI_TARGET
				}
			}
		}

		stage('Build, test, validate') {
			steps {
				bat 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File CI\\Run-CI.ps1 -Target %CI_TARGET% -EngineDir "%UE_ROOT%" -TestFilter "%TEST_FILTER%"'
			}
		}
	}

	post {
		always {
			junit allowEmptyResults: true, testResults: 'Saved/CI/Tests/junit.xml'
			archiveArtifacts allowEmptyArchive: true, artifacts: 'Saved/CI/Logs/**, Saved/CI/Tests/**, Saved/CI/Perf/**'
			script {
				// Before the regression check: a slower build is still a good package.
				if (env.CI_TARGET == 'Nightly' && currentBuild.currentResult == 'SUCCESS') {
					archiveArtifacts artifacts: 'Saved/CI/Package/**', fingerprint: true
				}
				if (fileExists('Saved/CI/Perf/REGRESSION')) {
					unstable("Perf regression (see Saved/CI/Perf/report.html):\n" + readFile('Saved/CI/Perf/REGRESSION'))
				}
			}
		}
		// Runs after everything above. The package is archived with the build by now, so drop the workspace's
		// copies (~2 GB). Intermediate and Binaries stay: without them every build compiles from clean.
		cleanup {
			dir('Saved/CI/Package') {
				deleteDir()
			}
			dir('Saved/StagedBuilds') {
				deleteDir()
			}
		}
	}
}
