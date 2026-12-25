anatomia_add_test(git_ignore DOMAIN fs)
anatomia_add_test(repo_path DOMAIN fs LINK anatomia_dag)
set_tests_properties(fs.repo_path PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/01")
anatomia_add_test(walk DOMAIN fs)
