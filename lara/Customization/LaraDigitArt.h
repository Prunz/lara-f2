#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN
// Application-local artwork. Digits are 0...9. -1 is the entire set.
FOUNDATION_EXPORT NSURL * _Nullable LDACustomURL(NSInteger digit);
FOUNDATION_EXPORT NSURL * _Nullable LDADefaultURL(NSInteger digit, BOOL animated);
// nil on success, otherwise a user-facing error. Run file operations off the UI thread.
FOUNDATION_EXPORT NSString * _Nullable LDAImportFile(NSURL *url, NSInteger digit);
FOUNDATION_EXPORT NSString * _Nullable LDAReset(NSInteger digit);
NS_ASSUME_NONNULL_END
