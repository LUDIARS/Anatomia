anatomia_add_test(headers DOMAIN spec_review LINK anatomia_spec_review_headers)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" spec_review.headers)

anatomia_add_test(review DOMAIN spec_review)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" spec_review.review)
