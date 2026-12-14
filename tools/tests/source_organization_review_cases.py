"""Exercise source review deadlines against synthetic Git history."""
import contextlib
from datetime import date
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ci'))
from source_organization import main
from source_organization_inventory import measure
from source_organization_reviews import pending_review_errors


PENDING = 'AUTHOR_GENERATED_PENDING_INDEPENDENT_REVIEW'


class PendingReviewTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name) / 'repository'
        self.root.mkdir()
        self.git('init', '-q')
        self.path = 'baseline.json'
        self.baseline = {'schema': 1, 'units': {}, 'manual_functions': {}}

    def git(self, *args, **kwargs):
        subprocess.run(['git', '-C', str(self.root), '-c', 'user.name=fixture',
                        '-c', 'user.email=fixture', '-c', 'commit.gpgSign=false', *args],
                       check=True, **kwargs)

    def commit(self, timestamp):
        (self.root / self.path).write_text(json.dumps(self.baseline))
        self.git('add', '.')
        self.git('commit', '-qm', 'Update synthetic baseline',
                 env={**os.environ, 'GIT_AUTHOR_DATE': timestamp, 'GIT_COMMITTER_DATE': timestamp})

    def errors(self, today, days=30):
        return pending_review_errors(self.root, self.path, self.baseline, days, today=today)

    def test_all_pending_source_statuses_expire_strictly_after_the_utc_boundary(self):
        statuses = [PENDING, 'AUTHOR_RECORDED_EXACT_SOURCE_PENDING_INDEPENDENT_REVIEW',
                    'AUTHOR_GENERATED_PENDING_INTEGRATOR_REVIEW_NO_NATIVE_ACCEPTANCE',
                    'PENDING_INDEPENDENT_EXACT_SOURCE_REVIEW', 'PROPOSED_AWAITING_INDEPENDENT_REVIEW']
        for index, status in enumerate(statuses):
            self.baseline['units'][f'x{index}.cpp'] = {'review_status': status}
        self.baseline['manual_functions']['x0.cpp'] = {'review_status': PENDING}
        self.commit('2026-01-01T23:30:00-02:00')
        self.assertEqual(self.errors(date(2026, 2, 1)), [])
        errors = self.errors(date(2026, 2, 2))
        self.assertEqual(len(errors), 6)
        for index in range(5):
            self.assertTrue(any(f'units x{index}.cpp:' in error for error in errors))
        self.assertTrue(any('manual_functions x0.cpp:' in error for error in errors))
        for error in errors:
            self.assertIn('2026-01-02', error)
            self.assertIn('30 days', error)

    def test_pending_status_spelling_and_malformed_types(self):
        record = {'review_status': ' ' + PENDING.lower() + ' '}
        self.baseline['units']['x.cpp'] = record
        self.commit('2026-01-01T00:00:00Z')
        record['review_status'] = PENDING
        self.assertEqual(len(self.errors(date(2026, 3, 1))), 1)
        for invalid in (None, [], {}, True):
            record['review_status'] = invalid
            with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, 'review_status'):
                self.errors(date(2026, 3, 1))

    def test_unrelated_pending_work_and_prior_metadata_are_not_source_debt(self):
        self.baseline['units'] = {
            'a.cpp': {'review_status': 'INDEPENDENT_EXACT_SOURCE_REVIEW_RUNTIME_PENDING'},
            'b.cpp': {'review_status': 'INDEPENDENT_SOURCE_METADATA_REVIEWED_NATIVE_PENDING'},
            'c.cpp': {'previous_review': {'review_status': PENDING}, 'rationale': PENDING},
        }
        self.baseline['manual_functions']['test/x.cpp'] = {'review_status': 'SOURCE_REVIEWED_RUNTIME_PENDING'}
        self.baseline['coverage_pending'] = {'x.cpp': {'reason': PENDING}}
        self.commit('2026-01-01T00:00:00Z')
        self.assertEqual(self.errors(date(2026, 3, 1), 0), [])

    def test_continuous_debt_survives_status_and_identifier_changes_until_resolved(self):
        item = {'review_status': PENDING, 'review': 'undated'}
        self.baseline['units']['x.cpp::f#1'] = item
        self.commit('2026-01-01T00:00:00Z')
        item.update(review_status='PROPOSED_AWAITING_INDEPENDENT_REVIEW', review='new-20260202')
        self.commit('2026-02-02T12:00:00Z')
        self.baseline['manual_functions']['x.cpp'] = {'review_status': PENDING}
        self.commit('2026-02-02T18:00:00Z')
        errors = self.errors(date(2026, 2, 2))
        self.assertEqual(len(errors), 1)
        self.assertIn('x.cpp::f#1', errors[0])
        item['review_status'] = 'REVIEWED_EXACT_SOURCE_ONLY'
        self.assertEqual(self.errors(date(2026, 2, 2), 0), [])
        self.commit('2026-02-02T20:00:00Z')
        item['review_status'] = PENDING
        self.commit('2026-02-03T00:30:00Z')
        errors = self.errors(date(2026, 2, 3), 0)
        self.assertEqual(len(errors), 1)
        self.assertIn('manual_functions x.cpp:', errors[0])

    def test_backdated_unrelated_change_does_not_age_a_recent_review(self):
        self.baseline['units']['x.cpp'] = {'review_status': PENDING}
        self.commit('2026-12-13T12:00:00Z')
        self.baseline['note'] = 'Unrelated edit from a misconfigured clock'
        self.commit('2026-10-27T12:00:00Z')
        self.assertEqual(self.errors(date(2026, 12, 14)), [])
        errors = self.errors(date(2026, 12, 14), 0)
        self.assertEqual(len(errors), 1)
        self.assertIn('2026-12-13', errors[0])

    def test_review_on_a_side_branch_ages_from_first_parent_integration(self):
        self.commit('2026-01-01T12:00:00Z')
        self.git('checkout', '-qb', 'pending')
        self.baseline['units']['x.cpp'] = {'review_status': PENDING}
        self.commit('2026-01-02T12:00:00Z')
        self.git('checkout', '-q', '-')
        stamp = '2026-02-20T12:00:00Z'
        self.git('merge', '-q', '--no-ff', '-m', 'Integrate proposed source review', 'pending',
                 env={**os.environ, 'GIT_AUTHOR_DATE': stamp, 'GIT_COMMITTER_DATE': stamp})
        self.assertEqual(self.errors(date(2026, 2, 21)), [])
        errors = self.errors(date(2026, 2, 21), 0)
        self.assertEqual(len(errors), 1)
        self.assertIn('2026-02-20', errors[0])

    def test_uncommitted_pending_transition_is_new_and_future_commit_dates_fail(self):
        self.commit('2026-01-01T00:00:00Z')
        self.baseline['units']['x.cpp'] = {'review_status': PENDING}
        self.assertEqual(self.errors(date(2026, 2, 1), 0), [])
        self.commit('2026-02-02T00:00:00Z')
        errors = self.errors(date(2026, 2, 1))
        self.assertEqual(len(errors), 1)
        self.assertIn('future', errors[0])

    def test_shallow_history_does_not_reset_an_existing_pending_review(self):
        self.baseline['units']['x.cpp'] = {'review_status': PENDING}
        self.commit('2026-01-01T00:00:00Z')
        self.baseline['note'] = 'Unrelated change'
        self.commit('2026-02-02T00:00:00Z')
        shallow = self.root.parent / 'shallow'
        self.git('clone', '-q', '--depth=1', self.root.as_uri(), str(shallow))
        with self.assertRaisesRegex(ValueError, 'full .*history'):
            pending_review_errors(shallow, self.path, self.baseline, 30, today=date(2026, 2, 2))

    def test_check_cli_default_custom_limit_and_ordinary_growth_diagnostics(self):
        data = b'# fixture\n' * 501
        (self.root / 'x.py').write_bytes(data)
        self.baseline['units']['x.py'] = {
            'review_status': PENDING, 'review': 'undated', 'rationale': 'Synthetic fixture',
            'kind': 'legacy', 'lines': 501, 'sha256': measure('x.py', data)['sha256']}
        self.commit('2001-01-01T00:00:00Z')
        output = self.root / 'result.json'
        args = ['check', '--root', str(self.root), '--baseline', self.path, '--base-ref', 'HEAD',
                '--output', str(output)]
        self.assertEqual(main(args), 1)
        self.assertIn('60 days', json.loads(output.read_text())['errors'][0])
        self.assertEqual(main(args + ['--max-pending-days', '1000000']), 0)
        self.assertEqual(json.loads(output.read_text())['errors'], [])
        (self.root / 'x.py').write_bytes(data + b'# growth\n')
        self.assertEqual(main(args + ['--max-pending-days', '0']), 1)
        errors = json.loads(output.read_text())['errors']
        self.assertIn('x.py: missing/stale exact-size review entry', errors)
        self.assertTrue(any('0 days' in error for error in errors))

    def test_limit_must_be_a_nonnegative_integer_for_check_only(self):
        for command, limit in [('check', '-1'), ('check', '0.5'), ('proposal', '0'), ('inventory', '5')]:
            with self.subTest(command=command, limit=limit), contextlib.redirect_stderr(io.StringIO()) as stderr:
                with self.assertRaises(SystemExit) as error:
                    main([command, '--root', str(self.root), '--max-pending-days', limit])
                self.assertEqual(error.exception.code, 2)
                self.assertIn('--max-pending-days', stderr.getvalue())


if __name__ == '__main__':
    unittest.main()
